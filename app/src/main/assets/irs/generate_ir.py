#!/usr/bin/env python3
"""Generate a SYNTHETIC neutral IR for testing the convolution path only.

Not a real cabinet IR. Exponential-decay noise, 48 kHz mono 16-bit WAV,
0.5 s. Replace with a licensed IR (record source + licence) before any
sound-quality claim. Usage: python3 generate_ir.py [out.wav]
"""
import math, random, struct, sys, wave

OUT = sys.argv[1] if len(sys.argv) > 1 else "synthetic-neutral-ir.wav"
SR, SECONDS = 48000, 0.12
random.seed(42)
frames = []
for i in range(int(SR * SECONDS)):
    decay = math.exp(-i / (SR * 0.03))
    frames.append(int(max(-1.0, min(1.0, 0.5 * random.uniform(-1, 1) * decay)) * 32767))
with wave.open(OUT, "wb") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
    w.writeframes(b"".join(struct.pack("<h", f) for f in frames))
print(f"wrote {OUT}: {len(frames)} frames @ {SR} Hz (SYNTHETIC — not a real cab IR)")
