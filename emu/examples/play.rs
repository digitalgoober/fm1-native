// Plays an FM-1 package through the engine for 8 seconds (a note, then PLAY) and prints its loudness:
//   cargo run --release --example play -- path/to/firmware.fwsc
fn main() {
    let pkg = std::fs::read(std::env::args().nth(1).unwrap()).unwrap();
    assert_eq!(fm1emu::fw_emu_load(pkg.as_ptr(), pkg.len()), 0);
    fm1emu::fw_boot();
    let (mut l, mut r) = (vec![0f32; 512], vec![0f32; 512]);
    let mut e = 0f64; let mut nz = 0usize;
    for i in 0..(44100 * 8 / 512) {
        if i == 44100 * 2 / 512 { fm1emu::fw_keys(1 << 7); fm1emu::fw_midi(0x90, 60, 100); }
        if i == 44100 * 35 / 10 / 512 { fm1emu::fw_keys(0); fm1emu::fw_midi(0x80, 60, 0); }
        if i == 44100 * 5 / 512 { fm1emu::fw_buttons(1 << 10); }
        if i == 44100 * 52 / 10 / 512 { fm1emu::fw_buttons(0); }
        fm1emu::fw_render(512, l.as_mut_ptr(), r.as_mut_ptr());
        for k in 0..512 { e += (l[k] as f64).powi(2); if l[k] != 0.0 { nz += 1; } }
    }
    println!("rms {} nonzero {}", (e / (44100.0 * 8.0)).sqrt(), nz);
}
