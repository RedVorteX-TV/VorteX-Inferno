# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
# Icono de VorteX Inferno: el de VorteX Inferno (proyecto original MIT, con «VORTEX») + «INFERNO» debajo, con el mismo acabado de metal y brillo.
import sys, cv2, numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
SRC, OUT, FONT = sys.argv[1], sys.argv[2], sys.argv[3]
base = Image.open(SRC).convert('RGB')
W, H = base.size
font = ImageFont.truetype(FONT, int(sys.argv[4]) if len(sys.argv) > 4 else 66)
cy = int(sys.argv[5]) if len(sys.argv) > 5 else 905
word = 'INFERNO'; track = 14
txt = Image.new('L', base.size, 0); d = ImageDraw.Draw(txt)
ws = [d.textbbox((0, 0), ch, font=font) for ch in word]
total = sum(r - l for l, t, r, b in ws) + track * (len(word) - 1)
x = (W - total) / 2
for ch, (l, t, r, b) in zip(word, ws):
    d.text((x - l, cy - (t + b) / 2), ch, font=font, fill=255); x += (r - l) + track
glyph = np.array(txt).astype(np.float32) / 255
out = np.array(base).astype(np.float32)
# Fondo: oscurecer una franja detrás para que se lea sobre la punta inferior
band = np.array(txt.filter(ImageFilter.MaxFilter(21)).filter(ImageFilter.GaussianBlur(14))).astype(np.float32) / 255
out = out * (1 - band[..., None] * 0.75)
glow = np.array(txt.filter(ImageFilter.GaussianBlur(9))).astype(np.float32) / 255
out = out + glow[..., None] * np.array([210, 70, 12]) * 0.95
edge = np.array(txt.filter(ImageFilter.MaxFilter(5))).astype(np.float32) / 255
out = out * (1 - edge[..., None] * 0.85) + edge[..., None] * np.array([25, 10, 6]) * 0.85
h, w = glyph.shape
rel = np.clip((np.arange(h)[:, None] - (cy - 32)) / 64.0, 0, 1)
top = np.array([245, 200, 160]); bot = np.array([170, 90, 52])
col = top * (1 - rel[..., None]) + bot * rel[..., None]
rng = np.random.default_rng(11); noise = cv2.GaussianBlur(rng.normal(0, 1, (h, w)).astype(np.float32), (0, 0), 1.4)
col = col * (1 + 0.18 * noise[..., None])
bev = cv2.GaussianBlur(glyph, (0, 0), 1.6); gx = cv2.Sobel(bev, cv2.CV_32F, 1, 0); gy = cv2.Sobel(bev, cv2.CV_32F, 0, 1)
col = col * np.clip(1 - 0.9 * (gx + gy), 0.6, 1.35)[..., None]
out = out * (1 - glyph[..., None]) + col * glyph[..., None]
Image.fromarray(np.clip(out, 0, 255).astype(np.uint8)).save(OUT)
