# allsquare-frp, patched for the Square Home

`allsquare-frp-windows-x86_64.exe` and `allsquare-frp-linux-x86_64` are Eric
Thill's allsquare-frp bridge
(github.com/divotmaker/allsquare, MIT / Apache-2.0, `LICENSE-MIT.txt`) at tag
v0.3.0 with `home-club-codes.patch` applied.

**Why:** allsquare sends the club codes it recorded from a Square Golf **Omni**
(categories 0-3). On the original Square / **Square Home** those categories mean
"swing stick", so every club armed the Home for the stick: the green light came
on only with the ball straight in front of the monitor. Real clubs on the Home
are categories 4 driver, 5 wood/hybrid, 6 iron/wedge, 7 putter, with the driver
as number 2 (the codes patrickhult/squaregolf-connector sends).

**What the patch does:** the bridge reads the monitor's hardware revision when
it connects (the Omni reports 3.1, the Home 1.5). Below 3 it sends the Home's
real-club codes; the Omni gets exactly what it got before. The connect log line
says which: `allsquare-frp: model …, hardware 1.5, firmware lm … (Square Home
club codes, OpenTee Golf build)`.

The patch's second commit arms the Home again after each shot. allsquare arms once,
when it connects, which is enough for the Omni; a Home reads one shot, then its
red lights go off and it stays "not ready" (issue 8). The bridge now arms a Home
1 second after every shot, and when it has rested for 7 seconds (up to 5 times in a
row), which covers a swing it couldn't read. Its log line is `allsquare-frp: armed
again with …`. The Omni is still armed once. Not yet tried on a real Home.

**Rebuild for Windows** (Rust from rustup; the toolchain version comes from the repo's
`rust-toolchain.toml`):

```
git clone https://github.com/divotmaker/allsquare && cd allsquare
git checkout v0.3.0
git am path/to/home-club-codes.patch
cargo test --features btleplug,frp,serde,testing
set RUSTFLAGS=-C target-feature=+crt-static
cargo build --release --features btleplug,frp --bin allsquare-frp
```

`+crt-static` builds the C runtime in, so players don't need the Visual C++
redistributable. Put the result here and update its sha256 in `lib/bridges.js`.

**Rebuild for Linux** (on Windows too, with no Linux linker: the BlueZ backend
is pure Rust, so a static musl build linked with Rust's own `rust-lld` needs no
sysroot, and it runs on any x86_64 Linux whatever its glibc). In the same
checkout:

```
rustup target add x86_64-unknown-linux-musl
cargo test --features bluez,frp,serde,testing
set CARGO_TARGET_X86_64_UNKNOWN_LINUX_MUSL_LINKER=rust-lld
cargo build --release --features bluez,frp --bin allsquare-frp --target x86_64-unknown-linux-musl
```

Copy `target/x86_64-unknown-linux-musl/release/allsquare-frp` here as
`allsquare-frp-linux-x86_64` and update its sha256 in `lib/bridges.js`.
(Upstream builds Linux for `x86_64-unknown-linux-gnu` on Ubuntu; that works
too, from Linux.)
