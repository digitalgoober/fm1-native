//! FM-1 Native's emulator engine. A firmware that has no native build runs as the FM-1 runs it: its
//! update package (.fwsc) on fm1-emu's emulated FM-1 (github.com/joakimeriksson/fm1-emu, MIT). This
//! library exports the same fw.h interface a native firmware does, plus `fw_emu_load`, which the
//! plugin calls with the package before anything else. Like a native firmware it keeps its state in
//! globals, so the plugin loads a private copy of it per instance; every call comes from one thread.

use fm1_soc::{machine, Action, FLASH_SIZE};
use std::os::raw::c_char;
use std::sync::Mutex;

const RATE: u32 = 44_100;
const MHZ: u64 = 240;
const SECTOR: usize = 4096;
/// the shortest a panel key stays down or up on the emulated clock (fm1-emu's plugin: 100 ms)
const KEY_MIN_MS: u64 = 100;
/// fw.h's encoder roles to the FM-1's matrix encoders
const ENC: [u8; 7] = [0, 1, 6, 2, 3, 4, 5];

struct State {
    pkg: Vec<u8>,
    error: Vec<u8>,
    save: Option<Vec<u8>>,
    m: Option<machine::Machine>,
    halted: bool,
    pending: Vec<f32>,
    buttons: u32,
    keys: u32,
    key_free: [u64; 64],
    key_last: [bool; 64],
    screen: Vec<u16>,
    flash_sum: u64,
    writes: u32,
    pot: u16,
    save_foreign: bool,
}

static STATE: Mutex<Option<State>> = Mutex::new(None);

fn with<T>(f: impl FnOnce(&mut State) -> T, otherwise: T) -> T {
    let mut g = match STATE.lock() { Ok(g) => g, Err(p) => p.into_inner() };
    match g.as_mut() { Some(s) => f(s), None => otherwise }
}

fn caught<T>(f: impl FnOnce() -> Result<T, String>) -> Result<T, String> {
    std::panic::catch_unwind(std::panic::AssertUnwindSafe(f)).unwrap_or_else(|p| {
        let said = p.downcast_ref::<&str>().map(|s| s.to_string()).or_else(|| p.downcast_ref::<String>().cloned());
        Err(format!("the emulator failed ({})", said.as_deref().unwrap_or("a panic")))
    })
}

/// fw.h's button bit to the FM-1's matrix key id
fn button_id(b: u32) -> u8 {
    match b { 12 => 0, 13 => 1, b => (b + 2) as u8 }
}

fn sum(flash: &[u8]) -> u64 {
    // FNV-1a over 8-byte words: changes whenever the firmware writes its flash
    let mut h: u64 = 0xcbf2_9ce4_8422_2325;
    for c in flash.chunks_exact(8) {
        h ^= u64::from_le_bytes(c.try_into().unwrap());
        h = h.wrapping_mul(0x0000_0100_0000_01b3);
    }
    h
}

impl State {
    fn key(&mut self, id: u8, down: bool) {
        let Some(m) = self.m.as_mut() else { return };
        let i = id as usize;
        let (now, hold) = (m.soc.periph.cycles, m.soc.periph.cycle_of_ms(KEY_MIN_MS));
        let at = self.key_free[i].max(now);
        if down == self.key_last[i] || (down && at - now > 2 * hold) {
            return;
        }
        self.key_last[i] = down;
        self.key_free[i] = at + hold;
        if at > now { m.soc.periph.schedule(at, Action::Key { id, down }); } else { m.soc.periph.apply(&Action::Key { id, down }); }
    }

    fn apply(&mut self, a: Action) {
        if let Some(m) = self.m.as_mut() { m.soc.periph.apply(&a); }
    }
}

/// The package to run: 0 when it is one, else see `fw_emu_error`.
#[no_mangle]
pub extern "C" fn fw_emu_load(pkg: *const u8, len: usize) -> i32 {
    if pkg.is_null() || len == 0 { return 1; }
    let bytes = unsafe { std::slice::from_raw_parts(pkg, len) }.to_vec();
    let checked = caught(|| fm1_soc::stock_from_package(&bytes, None).map(|_| ()));
    let mut g = match STATE.lock() { Ok(g) => g, Err(p) => p.into_inner() };
    let error = match &checked { Ok(()) => Vec::new(), Err(e) => e.clone().into_bytes() };
    *g = Some(State {
        pkg: bytes, error, save: None, m: None, halted: false, pending: Vec::with_capacity(8192),
        buttons: 0, keys: 0, key_free: [0; 64], key_last: [false; 64],
        screen: vec![0; 240 * 240], flash_sum: 0, writes: 0, pot: u16::MAX, save_foreign: false,
    });
    if checked.is_ok() { 0 } else { 1 }
}

/// Why the package would not load or the firmware stopped (NUL-terminated; empty = it runs).
#[no_mangle]
pub extern "C" fn fw_emu_error() -> *const c_char {
    static mut BUF: [u8; 512] = [0; 512];
    with(|s| {
        let n = s.error.len().min(511);
        unsafe {
            let b = &mut *std::ptr::addr_of_mut!(BUF);
            b[..n].copy_from_slice(&s.error[..n]);
            b[n] = 0;
            b.as_ptr() as *const c_char
        }
    }, b"no package\0".as_ptr() as *const c_char)
}

#[no_mangle]
pub extern "C" fn fw_rate() -> u32 { RATE }

#[no_mangle]
pub extern "C" fn fw_save_size() -> u32 { FLASH_SIZE as u32 }

#[no_mangle]
pub extern "C" fn fw_save_get(buf: *mut u8) {
    if buf.is_null() { return; }
    with(|s| {
        let out = unsafe { std::slice::from_raw_parts_mut(buf, FLASH_SIZE) };
        match s.m.as_ref() {
            Some(m) => out.copy_from_slice(&m.soc.flash.mem[..FLASH_SIZE]),
            None => out.fill(0xff),
        }
    }, ());
}

#[no_mangle]
pub extern "C" fn fw_save_put(buf: *const u8) {
    with(|s| {
        s.save = (!buf.is_null()).then(|| unsafe { std::slice::from_raw_parts(buf, FLASH_SIZE) }.to_vec());
        s.save_foreign = false;
    }, ());
}

/// a save made by another build of this firmware (it was updated since): only its settings are kept
#[no_mangle]
pub extern "C" fn fw_save_put_foreign(buf: *const u8) {
    fw_save_put(buf);
    with(|s| s.save_foreign = true, ());
}

#[no_mangle]
pub extern "C" fn fw_save_writes() -> u32 {
    with(|s| {
        if let Some(m) = s.m.as_ref() {
            if !m.soc.flash.busy() {
                let h = sum(&m.soc.flash.mem);
                if h != s.flash_sum { s.flash_sum = h; s.writes = s.writes.wrapping_add(1); }
            }
        }
        s.writes
    }, 0)
}

#[no_mangle]
pub extern "C" fn fw_boot() {
    with(|s| {
        if !s.error.is_empty() { s.halted = true; return; }
        let save = s.save.take();
        let pkg = std::mem::take(&mut s.pkg);
        let booted = caught(|| {
            let st = fm1_soc::stock_from_package(&pkg, None)?;
            let opts = machine::Options { mhz: MHZ, jit: true, lcd_timed: false, sfc: false, ..Default::default() };
            let mut m = machine::Machine::from_stock(st, &opts);
            // a save: the sectors of it that differ from the package's own flash. A save from another
            // build of the firmware (it was updated: its code, from sector 0, differs) keeps only what was
            // written where this build's flash is blank, its settings, and never the old build's code
            if let Some(img) = save.as_ref().filter(|i| i.len() == FLASH_SIZE) {
                let fresh = m.soc.flash.mem.clone();
                let foreign = s.save_foreign;
                let blank = |k: usize| fresh[k * SECTOR..(k + 1) * SECTOR].iter().all(|&b| b == 0xff);
                let sectors: Vec<(u32, &[u8])> = (0..FLASH_SIZE / SECTOR)
                    .filter(|&k| img[k * SECTOR..(k + 1) * SECTOR] != fresh[k * SECTOR..(k + 1) * SECTOR])
                    .filter(|&k| !foreign || blank(k))
                    .map(|k| ((k * SECTOR) as u32, &img[k * SECTOR..(k + 1) * SECTOR]))
                    .collect();
                m.restore_sectors(&sectors)?;
            }
            Ok(m)
        });
        s.pkg = pkg;
        match booted {
            Ok(m) => {
                s.flash_sum = sum(&m.soc.flash.mem);
                s.m = Some(m);
                s.halted = false;
                // MASTER as the plugin set it before the boot (else the pot reads 0: silence)
                let pot = if s.pot == u16::MAX { 800 } else { s.pot };
                s.apply(Action::Adc { ch: 4, value: pot });
            }
            Err(e) => { s.error = format!("the firmware did not start: {e}").into_bytes(); s.halted = true; }
        }
    }, ());
}

#[no_mangle]
pub extern "C" fn fw_render(n: u32, l: *mut f32, r: *mut f32) {
    if l.is_null() || r.is_null() { return; }
    let (l, r) = unsafe { (std::slice::from_raw_parts_mut(l, n as usize), std::slice::from_raw_parts_mut(r, n as usize)) };
    l.fill(0.0);
    r.fill(0.0);
    with(|s| {
        let want = 2 * n as usize;
        // the firmware makes its audio a DMA half at a time: run until there is enough
        let mut guard = 0;
        while s.pending.len() < want && !s.halted && guard < 400 {
            guard += 1;
            let Some(m) = s.m.as_mut() else { break };
            let ran = caught(|| m.run(20_000));
            let a = std::mem::take(&mut m.soc.periph.audio);
            s.pending.extend(a.iter().map(|&x| x as f32 / 32768.0));
            if let Err(e) = ran {
                s.error = format!("the firmware stopped: {e}").into_bytes();
                s.halted = true;
            }
        }
        let have = (s.pending.len() / 2).min(n as usize);
        for i in 0..have {
            l[i] = s.pending[2 * i];
            r[i] = s.pending[2 * i + 1];
        }
        s.pending.drain(..2 * have);
    }, ());
}

/// 240 x 240 RGB565, high byte first (fw.h), from the emulated panel's frame buffer
#[no_mangle]
pub extern "C" fn fw_screen() -> *const u16 {
    let mut g = match STATE.lock() { Ok(g) => g, Err(p) => p.into_inner() };
    match g.as_mut() {
        Some(s) => {
            if let Some(m) = s.m.as_ref() {
                for (d, &p) in s.screen.iter_mut().zip(m.soc.lcd.fb.iter()) { *d = p.swap_bytes(); }
            }
            s.screen.as_ptr()
        }
        None => std::ptr::null(),
    }
}

#[no_mangle]
pub extern "C" fn fw_buttons(labels: u32) {
    with(|s| {
        let changed = labels ^ s.buttons;
        s.buttons = labels;
        for b in 0..14u32 {
            if changed >> b & 1 != 0 { s.key(button_id(b), labels >> b & 1 != 0); }
        }
    }, ());
}

#[no_mangle]
pub extern "C" fn fw_keys(mask: u32) {
    with(|s| {
        let changed = mask ^ s.keys;
        s.keys = mask;
        for k in 0..27u32 {
            if changed >> k & 1 != 0 {
                let down = mask >> k & 1 != 0;
                if down { s.apply(Action::KeyVel { vel: 100 }); }
                s.key(14 + k as u8, down);
            }
        }
    }, ());
}

#[no_mangle]
pub extern "C" fn fw_enc(role: i32, steps: i32) {
    if !(0..7).contains(&role) || steps == 0 { return; }
    with(|s| s.apply(Action::Enc { enc: ENC[role as usize], clicks: steps }), ());
}

#[no_mangle]
pub extern "C" fn fw_master(v: u32) {
    with(|s| {
        // (before the boot it is kept, and set once the machine runs)
        let v = v.min(1023) as u16;
        if v != s.pot || s.m.is_none() { s.pot = v; s.apply(Action::Adc { ch: 4, value: v }); }
    }, ());
}

#[no_mangle]
pub extern "C" fn fw_midi(status: u8, d1: u8, d2: u8) {
    with(|s| {
        let len = match status {
            0xf8..=0xff | 0xf6 => 1,
            0xc0..=0xdf | 0xf1 | 0xf3 => 2,
            _ => 3,
        };
        for &b in &[status, d1, d2][..len] { s.apply(Action::Midi { b }); }
    }, ());
}

#[no_mangle]
pub extern "C" fn fw_lit() -> u32 {
    with(|s| {
        let Some(m) = s.m.as_mut() else { return 0 };
        let leds = m.soc.periph.led_shown();
        let mut bits = 0u32;
        for b in 0..14u32 {
            if leds[button_id(b) as usize] > 0.5 { bits |= 1 << b; }
        }
        if bits >> 10 & 1 != 0 { bits |= 1 << 14; }   // PLAY's LED is green
        bits
    }, 0)
}

#[no_mangle]
pub extern "C" fn fw_test_heavy() -> i32 { 0 }
