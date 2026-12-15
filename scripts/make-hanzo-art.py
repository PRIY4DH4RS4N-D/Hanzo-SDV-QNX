"""Pack HD HANZO render assets for the QNX software renderer."""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets"
SRC = ROOT / "src"


def rows(out, words, width, digits):
    for start in range(0, len(words), width):
        out.write("    " + ",".join(f"0x{v:0{digits}x}" for v in words[start:start+width]) + ",\n")


def sprite(out, name, plate, width, height=0):
    bounds = plate.getchannel("A").point(lambda v: 255 if v >= 64 else 0).getbbox()
    if bounds is None:
        raise ValueError(f"{name} is empty")
    plate = plate.crop(bounds)
    if height:
        width = min(width, round(plate.width*height/plate.height))
    plate = plate.resize((width,round(plate.height*width/plate.width)),Image.Resampling.LANCZOS)
    words = [(round(a/17)<<24)|(r<<16)|(g<<8)|b for r,g,b,a in plate.getdata()]
    out.write(f"static const uint32_t {name}_pixels[] = {{\n")
    rows(out,words,12,8)
    out.write(f"}};\nstatic const FleetCar {name} = {{{plate.width},{plate.height},{name}_pixels}};\n")


with (SRC / "cockpit_road_art.inc").open("w", encoding="ascii") as out:
    sprite(out,"road_hanzo",Image.open(ASSETS/"hanzo-coupe.png").convert("RGBA"),432)
    fleet = Image.open(ASSETS/"hanzo-fleet.png").convert("RGBA")
    for i,name in enumerate(("road_truck","road_motorcycle","road_van")):
        plate = fleet.crop((fleet.width*i//3,0,fleet.width*(i+1)//3,fleet.height))
        sprite(out,name,plate,232,264)

with (SRC / "cockpit_film_atlas.inc").open("w", encoding="ascii") as out:
    source = Image.open(ASSETS/"hanzo-film.png").convert("RGB")
    width,height = 1024,192
    out.write(f"enum {{ FILM_W = {width}, FILM_H = {height} }};\n")
    for i in range(3):
        plate = source.crop((0,source.height*i//3+2,source.width,source.height*(i+1)//3-2))
        plate = plate.resize((width,height),Image.Resampling.LANCZOS)
        words = [(r>>3)<<11|(g>>2)<<5|(b>>3) for r,g,b in plate.getdata()]
        out.write(f"static const uint16_t film_plate_{i}[] = {{\n")
        rows(out,words,20,4)
        out.write("};\n")
