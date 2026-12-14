"""Pack the approved page backplates, font masks and slot geometry for the native renderer."""
import json
from pathlib import Path
import zlib
from PIL import Image, ImageDraw, ImageFont

ART=Path(__file__).with_name("artwork")
WIDTH, HEIGHT = 1172,400
# New glyphs go at the end so the indices of the others stay put.
SYMBOLS="~0123456789-+.,^% ABCDEFGHIKLMNOPQRSTUVWYabcdefghijklmnopqrstuvwxyz/:()?&#JXZ;"
KEYS=("OIL_PRESSURE OIL_PRESSURE_MIN OIL_PRESSURE_MARGIN OIL_TEMP RPM COOLANT_TEMP_F "
      "RADIATOR_OUTLET_TEMP COOLANT_RADIATOR_DELTA FAN_REQUEST_PERCENT TURBO_PUMP_TARGET_RPM "
      "TURBO_PUMP_SPEED_RPM TURBO_PUMP_CURRENT_AMPS INTAKE_TEMP AMBIENT_TEMP HEAT_SOAK_DELTA "
      "INTAKE_MANIFOLD_PRESSURE IGN_FIRE_ANGLE_CYL_1 IGN_FIRE_ANGLE_CYL_2 IGN_FIRE_ANGLE_CYL_3 "
      "IGN_FIRE_ANGLE_CYL_4 IGN_FIRE_ANGLE_CYL_5 IGN_FIRE_ANGLE_CYL_6 IGN_OUTPUT_ANGLE "
      "IGN_ACTUAL_ANGLE IGN_TORQUE_TARGET_ANGLE "
      "PRE_THROTTLE_TEMP RAIL_PRESSURE RAIL_REQUEST LAMBDA FUEL_TEMPERATURE RAIL_ERROR PEAK_BOOST PEAK_FUEL_FLOW FUEL_REMAINING").split()

def array(name, data):
    return "static const unsigned char "+name+"[]={\n"+",\n".join(
        ",".join(map(str,data[i:i+64])) for i in range(0,len(data),64))+"\n};\n"


def export(out, font):
    imgs=[Image.open(ART/f"page-{i}.png").convert("RGB") for i in range(1,4)]
    colors=Image.new("RGB",(WIDTH,HEIGHT*len(imgs)))
    for i,im in enumerate(imgs): colors.paste(im,(0,i*HEIGHT))
    reference=colors.quantize(colors=144)
    # Pad to 144 entries so the ink indices stay fixed whatever the backplates hold.
    palette=[0,0,0]+(reference.getpalette()[:144*3]+[0]*(144*3))[:144*3]
    inks=("b7cad9","00a9fa","39ca77","ffb020","ff4d4f","fafafa")
    for rgb in inks:
        for j in range(1,17):
            for v in bytes.fromhex(rgb): palette.append(round(v*j/16))
    # Keep the topic pages' palette and ink indices stable. Use the
    # remaining palette slots for the distance rings and their darker bands.
    for rgb in ("07151b","0a1c23","0c242c","709ba9","98c3d0","739fac","537782","c3dce4"):
        palette.extend(bytes.fromhex(rgb))
    # Bar tracks are drawn at runtime in the Home track colour.
    track=len(palette)//3
    palette.extend(bytes.fromhex("0d252d"))
    code=array("palette",bytes(palette))
    code+=f"enum {{ TRACK_INDEX={track} }};\n"
    for i,im in enumerate(imgs):
        indices=im.quantize(palette=reference,dither=Image.Dither.NONE).tobytes()
        # Unused entries in the PIL palette are black and can be returned for black.
        black=reference.getpixel((0,0))
        table=bytes((i if i<144 else black)+1 for i in range(256))
        code+=array(f"background{i+1}",zlib.compress(indices.translate(table),9))
    g_reference=Image.new("P",(1,1))
    g_reference.putpalette(palette+[0]*(768-len(palette)))
    opaque=bytes(i if 0<i<len(palette)//3 else black+1 for i in range(256))
    # G Meter, MHD+, Head unit stats, Bootmod3 and MG Flasher (page-7 and
    # page-8, shown on the MHD+ page when the installer chose them) and the
    # notice that SupraLink is free (page-9, free_notice.h) map straight onto
    # the complete palette.
    for page in (4,5,6,7,8,9):
        indices=Image.open(ART/f"page-{page}.png").convert("RGB").quantize(
            palette=g_reference,dither=Image.Dither.NONE).tobytes()
        code+=array(f"background{page}",zlib.compress(indices.translate(opaque),9))
    # The G meter tints these disc bands inside the reach area.
    from g_meter_art import BANDS
    bands=[]
    for _,rgb in BANDS:
        index=Image.new("RGB",(1,1),rgb).quantize(palette=g_reference,dither=Image.Dither.NONE).getpixel((0,0))
        assert tuple(palette[3*index:3*index+3])==rgb and opaque[index]==index, rgb
        bands.append(index)
    code+="enum {{ METER_BAND_OUTER={}, METER_BAND_MIDDLE={}, METER_BAND_INNER={} }};\n".format(*bands)
    code+='static const Backplate art[]={{0,0},'+','.join(
        f'{{background{i},sizeof background{i}}}' for i in range(1,7))+'};\n'
    code+='static const Backplate bm3Backplate={background7,sizeof background7};\n'
    code+='static const Backplate mgBackplate={background8,sizeof background8};\n'
    code+='static const Backplate noticeBackplate={background9,sizeof background9};\n'
    face=ImageFont.truetype(font,64)
    mask=bytearray(); widths=[]
    for char in SYMBOLS:
        glyph={"^":"°","~":"Δ"}.get(char,char)
        w=max(1,round(face.getlength(glyph)))
        im=Image.new("L",(w,80))
        ImageDraw.Draw(im).text((0,0),glyph,font=face,fill=255)
        widths.append((len(mask),w)); mask.extend(im.tobytes())
    code+=array("fontMask",mask)
    code+='static const char chars[]='+json.dumps(SYMBOLS)+';\n'
    code+='static const Glyph font[]={'+','.join('{%d,%d}'%v for v in widths)+'};\n'
    out.write_text(code+layout_code())


def layout_code():
    code='enum Key {'+','.join(KEYS)+', KEY_COUNT};\n'
    slots=[]
    for page,items in enumerate(json.loads((ART/"layout.json").read_text()),1):
        for kind,key,x,y,w,h,lo,hi in items:
            slots.append(f'{{{page},{kind.upper()},{key},{x},{y},{w},{h},{lo},{hi}}}')
    code+='static const Slot slots[]={\n'+',\n'.join(slots)+'};\n'
    return code
