"""Create a compact alpha mask for each glyph in the dashboard fonts."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

WHITE, CAPTION = "#FAFAFA", "#D2E8F8"
BLUE, GREEN, AMBER, RED = "#00A9FA", "#00F53A", "#FFC51B", "#FF393E"
# (x, y, width, height, alignment, font index)
LAYOUT = [(64,140,266,73,1,0),(267,42,126,40,2,1)]
def overview_readout(slot):
    return (480,50+94*slot,214,56,1,6)

LAYOUT += [overview_readout(i) for i in (0,2,3)]
LAYOUT += [(789,24+56*i,150,44,0,3) for i in range(3)]
for wheel in range(4):
    right=wheel%2
    x=1000 if right else 714
    y=215+103*(wheel//2)
    LAYOUT.extend([(x,y,158,37,2*right,4),(x,y+37,158,32,2*right,5)])
LAYOUT.append((416,27,56,22,1,7))  # Red brake percentage.
LAYOUT.append(overview_readout(1))  # Oil pressure below AFR.
LAYOUT.append((416,359,56,22,1,7))  # Blue accelerator percentage.
CAPTION_FACE = 7
LAYOUT.append((818,191,112,22,2,CAPTION_FACE))  # Pressure context beside FRONT LEFT.
FONTS = [(56,73,57),(30,40,30),(52,69,55),(33,44,33),(29,37,30),(25,32,26),(44,56,45),(12,22,16)]
SYMBOLS = "0123456789-.^FCPSI %"
CAPTION_ONLY = "OLDWARMEU"
# The metric pressure unit is appended after the caption letters in every face,
# matching readout.h symbols[] and the committed atlas layout.
METRIC_UNIT = "bar"

def export_atlas(dest, bold, regular):
    rows=[]
    atlas=bytearray()
    for index,(size,height,baseline) in enumerate(FONTS):
        font=ImageFont.truetype(regular if index==5 else bold,size)
        face=[]
        for symbol in SYMBOLS + CAPTION_ONLY + METRIC_UNIT:
            if symbol in CAPTION_ONLY and index != CAPTION_FACE:
                face.append((0,0))
                continue
            glyph="°" if symbol=="^" else symbol
            width=max(1,round(font.getlength(glyph)))
            mask=Image.new("L",(width,height))
            ImageDraw.Draw(mask).text((0,baseline),glyph,font=font,fill=255,anchor="ls")
            face.append((len(atlas),width))
            atlas.extend(mask.tobytes())
        rows.append("{"+",".join("{%d,%d}"%g for g in face)+"}")
    with Path(dest).open("w",encoding="ascii") as f:
        f.write("static const Row rows[]={"+",".join("{%d,%d,%d,%d}"%(w,h,a,s) for x,y,w,h,a,s in LAYOUT)+"};\n")
        f.write(f"static const Glyph glyphs[][{len(SYMBOLS + CAPTION_ONLY + METRIC_UNIT)}]={{"+",".join(rows)+"};\n")
        f.write("static const unsigned char masks[]={\n")
        for i in range(0,len(atlas),48):
            f.write(",".join(map(str,atlas[i:i+48]))+",\n")
        f.write("};\n")
