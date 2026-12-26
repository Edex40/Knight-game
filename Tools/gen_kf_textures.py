# Generates small helper textures for the game (footprint print for M_KFFootprint).
from PIL import Image, ImageDraw, ImageFilter
import os

def make_footprint(path, w=128, h=256):
    img = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(img)
    # Sole: wide forefoot, narrow arch, rounded heel.
    d.ellipse((22, 10, 106, 132), fill=235)          # ball of the foot
    d.polygon([(44, 112), (92, 112), (86, 170), (48, 170)], fill=150)  # arch (lighter)
    d.ellipse((34, 150, 98, 244), fill=230)          # heel
    # Toe marks
    for i, (tx, ty, r) in enumerate([(30, 30, 13), (56, 20, 14), (82, 24, 13), (100, 44, 11)]):
        d.ellipse((tx - r, ty - r, tx + r, ty + r), fill=0)
    img = img.filter(ImageFilter.GaussianBlur(2.2))
    # Tread cuts: horizontal grooves in the forefoot and heel, faint.
    d2 = ImageDraw.Draw(img)
    for y in range(30, 130, 16):
        d2.line((18, y, 110, y), fill=70, width=3)
    for y in range(160, 244, 16):
        d2.line((30, y, 102, y), fill=70, width=3)
    img = img.filter(ImageFilter.GaussianBlur(1.2))
    alpha = img.point(lambda v: int(v * 0.95))
    rgba = Image.new("RGBA", (w, h), (255, 255, 255, 0))
    rgba.putalpha(alpha)
    rgba.save(path)

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "tex")
os.makedirs(out, exist_ok=True)
make_footprint(os.path.join(out, "footprint.png"))
print("footprint.png written")
