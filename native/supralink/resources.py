"""Generate the native RHMI screen and its ImageID resources."""
import argparse
import math
import json
from io import BytesIO
from pathlib import Path
from xml.etree import ElementTree as ET
from zipfile import ZipFile, ZIP_DEFLATED
from PIL import Image, ImageDraw, ImageFont
from topic_art import ART, export as export_topics
from footer_layout import BUTTON_GAP, BUTTON_WIDTH, TAB_ACTIONS, button_left
from readout_art import AMBER, BLUE, CAPTION, GREEN, LAYOUT, RED, WHITE, export_atlas
from tire_menu import add_tire_menus
from limit_menu import add_limit_menus
from shift_menu import add_shift_points
from color_menu import add_display_options
from option_order import order_options
from menu_help import add_help
from value_menu import add_value_checkbox
from stats_menu import add_stats_option, add_stats_tab
from swipe_widget import WIDGET_NAME, write_widget_db
from mhd_menu import add_mhd_tab
from tuning_menu import add_tuning
from stats_footer import BM3_SETS, MG_SETS, SETS as FOOTER_SETS, PAGES as BASE_PAGES
W, H = 1172, 400
BG, PANEL, EDGE, TRACK = "#000000", "#010303", "#175363", "#0D252D"

def dial_point(radius, degree):
    angle = math.radians(degree)
    return 179 + radius * math.cos(angle), 168 + radius * math.sin(angle)

def neutral_dial(font, ticks):
    face = Image.new("RGBA", (358, 337))
    draw = ImageDraw.Draw(face)
    def cap(point, radius, color):
        x, y = point
        draw.ellipse((x-radius, y-radius, x+radius, y+radius), fill=color)
    draw.arc((15, 4, 343, 332), 90, 360, fill=TRACK, width=22)
    for angle in (90, 360):
        cap(dial_point(153, angle), 10, TRACK)
    for angle in list(range(90, 181, 9)) + [225, 270, 315, 360]:
        major = angle % 90 == 0
        p, q = dial_point(110 if major else 122, angle), dial_point(134, angle)
        width = 6 if major else 4
        draw.line((p, q), fill=CAPTION, width=width)
        for point in (p, q):
            cap(point, width//2, CAPTION)
    for v, tick in enumerate(ticks):
        draw.text(dial_point(91, 90 + 90*v), tick, font=font, fill=CAPTION, anchor="mm")
    return face

def build(out, font, regular, profile_path=Path(__file__).with_name("tire_temperature_profiles.json")):
    out.mkdir(parents=True, exist_ok=True)
    fonts = {s: ImageFont.truetype(font, s) for s in (13,16,18,20,24,30)}
    tree = ET.ElementTree(ET.Element("pluginApps"))
    app = ET.SubElement(tree.getroot(), "pluginApp", applicationType="VehicleInformation", applicationWeight="210", text="SupraLink")
    entry = ET.SubElement(app,"entryButton",id="1",action="10",previewModel="154")
    ET.SubElement(ET.SubElement(entry,"properties"),"property",id="23",value="2")
    actions = ET.SubElement(app,"actions")
    ET.SubElement(actions,"hmiAction",id="10",target="100")
    for i in range(17):
        ET.SubElement(actions,"raAction",id=str(40+i))
    models = ET.SubElement(app,"models")
    # The J29 theme draws an extended link from the native cursor. Keep the
    # tab focusable, and let the dashboard artwork indicate the active page.
    state = ET.SubElement(ET.SubElement(app,"hmiStates"),"hmiState",id="100",text=app.attrib["text"],
                          disableCursorLink="true")
    # Keep the original IDs and cutoffs for migrating existing installations.
    catalog = json.loads(profile_path.read_text(encoding="utf-8"))
    if catalog["schema_version"] != 1 or catalog["threshold_unit"] != "C":
        raise ValueError("Unsupported tire profile catalog")
    profiles = catalog["profiles"]
    ids = [p["id"] for p in profiles]
    if len(set(ids)) != len(ids) or "michelin-pilot-sport-4-s" not in ids:
        raise ValueError("Invalid tire profile IDs")
    table = []
    for i, profile in enumerate(profiles):
        limits = [profile["limits_c"][key] for key in ("cold_below","hot_at","very_hot_at")]
        if not all(math.isfinite(v) for v in limits) or not limits[0] < limits[1] < limits[2]:
            raise ValueError(f"Invalid tire temperatures for {profile['id']}")
        if len(profile["id"].encode()) >= 96:
            raise ValueError("Tire profile ID exceeds preference capacity")
        fields = [str(i),json.dumps(profile["id"]),json.dumps(profile["name"]),*map(str,limits)]
        table.append("TIRE_PROFILE(" + ", ".join(fields) + ")")
    (out.parent/"tire_profiles.inc").write_text("\n".join(table)+"\n",encoding="utf-8")
    opts = ET.SubElement(state,"optionComponents")
    ET.SubElement(models, "raBoolModel", id="3636")
    ET.SubElement(actions, "hmiAction", id="4411", target="4410")
    group = ET.SubElement(opts, "button", id="4412", action="4411", text="Shift lights")
    add_help(app, group, 4420, ("Choose when the", "shift lights flash."))
    menu = ET.SubElement(app.find("hmiStates"), "hmiState", id="4410", parentId="100", text="Shift lights")
    choices = ET.SubElement(menu, "components")
    shift = ET.SubElement(choices, "checkbox", id="300", action="40", model="3636", text="RPM shift lights")
    add_help(app, shift, 4390, ("Show the RPM lights", "as engine speed", "nears the RPM set", "in Shift points."))
    ET.SubElement(actions, "raAction", id="4413")
    ET.SubElement(models, "raBoolModel", id="4414")
    alerts = ET.SubElement(choices, "checkbox", id="4415", action="4413", model="4414",
                           text="Flash for red alerts")
    add_help(app, alerts, 4430, ("Flash for red alerts", "while active or", "until a past alert", "has been viewed."))
    add_shift_points(app, menu)
    components = ET.SubElement(state,"components")
    def component(kind, cid, x,y,w,h, **attrs):
        item=ET.SubElement(components,kind,id=str(cid),**attrs)
        props=ET.SubElement(item,"properties")
        for key,value in [(20,x+24),(21,y+13),(9,w),(10,h)]:
            ET.SubElement(props,"property",id=str(key),value=str(value))
        if kind=="image":
            ET.SubElement(props,"property",id="2",value="false")
            ET.SubElement(props,"property",id="3",value="true")
        return props
    def pic(slot,x,y,w,h):
        model=70+slot
        ET.SubElement(models,"raImageModel",id=str(model))
        component("image",210+slot,x,y,w,h,model=str(model))
    def canvas(size):
        return Image.new("RGBA",size,(0,0,0,0))
    def store(z,idx,im):
        buf=BytesIO()
        im.save(buf,format="PNG")
        z.writestr(f"{idx}.png",buf.getvalue())
    with ZipFile(out/"SupraLink_ALL_Images.zip","w",ZIP_DEFLATED) as z:
        im=Image.new("RGBA",(W,H),BG)
        d=ImageDraw.Draw(im)
        def panel(box): d.rounded_rectangle(box,9,fill=PANEL,outline=EDGE)
        panel((0,20,407,391)); panel((415,20,472,391))
        for j,caption in enumerate(("AFR","","INTAKE AIR","OUTSIDE")):
            y=20+j*94
            panel((480,y,693,y+89))
            d.text((586,y+7),caption,font=fonts[20],fill=CAPTION,anchor="mt")
        for j,sym in enumerate(("oil","cool","gear")):
            panel((701,20+j*56,1171,71+j*56))
            cx,cy=733,45+j*56
            if sym=="gear":
                ring=[(cx+math.cos(t*math.pi/16)*(19 if t%4 in (0,1) else 15),cy+math.sin(t*math.pi/16)*(19 if t%4 in (0,1) else 15)) for t in range(32)]
                d.polygon(ring,fill=WHITE); d.ellipse((cx-7,cy-7,cx+7,cy+7),fill=PANEL)
            else:
                asset="oil-can.png" if sym=="oil" else "coolant-thermometer.png"
                with Image.open(Path(__file__).with_name(asset)) as icon:
                    im.alpha_composite(icon,(cx-icon.width//2,cy-icon.height//2))
            d.line((773,cy-18,773,cy+18),fill=WHITE,width=2)
            for x,caption,color in [(971,"COLD",BLUE),(1053,"NORMAL",GREEN),(1138,"HOT",RED)]:
                d.text((x,cy+9),caption,font=fonts[13],fill=color,anchor="mt")
        d.text((393,28),"PEAK",font=fonts[16],fill=AMBER,anchor="rt")
        turbo=Image.open(Path(__file__).with_name("turbo-cluster.png")).convert("RGBA")
        im.alpha_composite(turbo.resize((77,77),Image.Resampling.LANCZOS),(263,269))
        for i,corner in enumerate(("FRONT LEFT","FRONT RIGHT","REAR LEFT","REAR RIGHT")):
            right=i%2; top=190+103*(i//2); left=701+238*right
            panel((left,top,left+232,top+97))
            d.text((left+(220 if right else 12),top+6),corner,font=fonts[16],fill=CAPTION,anchor="rt" if right else "lt")
            tx=left+(24 if right else 207)
            d.rounded_rectangle((tx-19,top+27,tx+19,top+89),radius=10,fill="#465561")
        # Both faces use the same vacuum-to-boost sweep from -1 to +2 bar.
        for image_id, unit, ticks in ((5100, "PSI", ("-14.5", "0", "14.5", "29")),
                                     (5101, "bar", ("-1", "0", "1", "2"))):
            face = im.copy()
            labels = ImageDraw.Draw(face)
            labels.text((586,121), f"OIL PRESSURE ({unit})", font=fonts[20], fill=CAPTION, anchor="mt")
            labels.text((200,222), unit, font=fonts[30], fill=CAPTION, anchor="mt")
            face.alpha_composite(neutral_dial(fonts[24], ticks), (18, 32))
            store(z, image_id, face)
        pic(7,0,0,W,H)
        for i,c in enumerate(("#465561",BLUE,GREEN,"#FF801E",RED)):
            tire=canvas((41,65))
            ImageDraw.Draw(tire).rounded_rectangle((1,1,39,63),10,fill=c)
            store(z,51900+i,tire)
        for i in range(4):
            pic(9+i,701+238*(i%2)+(24 if i%2 else 207)-20,216+103*(i//2),41,65)
        for j in range(92):
            marker=canvas((358,337))
            if j:
                x,y=dial_point(153,90+3*(j-1))
                ImageDraw.Draw(marker).ellipse((x-10,y-10,x+10,y+10),fill=AMBER)
            store(z,51800+j,marker)
        pic(0,18,32,358,337)
        pic(8,18,32,358,337)
        # Pedal bars: 14 px wide, centred in the narrow card between the dial and AFR.
        for idx,(color,x) in enumerate(((BLUE,447),(RED,424))):
            for j in range(299):
                im=canvas((16,298)); d=ImageDraw.Draw(im)
                d.rounded_rectangle((1,0,14,297),5,fill=TRACK)
                if j>1: d.rounded_rectangle((1,298-j,14,297),min(5,(j-1)//2),fill=color)
                if not j: d.line((3,293,12,286),fill=CAPTION,width=2)
                store(z,53000+idx*300+j,im)
            pic(1+idx,x,56,16,298)
        # Fluid temperature bars, one set of frames per Options > Color coding > Bar colors mode
        # (bar_colors.h). The track keeps the COLD/NORMAL/HOT zones; a white tick
        # marks the value. Frame 0 has no reading; 1-10 cold, 11-33 normal,
        # 34-43 hot (plugin.cpp).
        #   51400 Fill: dim zones, the fill runs from the left in the colour of
        #         the current zone, the same colour as the number beside it.
        #   51450 All zones: every zone in full colour, also without a reading.
        #   51500 Active zone: dim zones, only the zone of the value in colour.
        # On a full-colour zone the tick has a dark edge.
        zones=((2,46,BLUE),(48,166,GREEN),(168,210,RED))
        def dim(c,a=.28):
            return tuple(round(int(c[i:i+2],16)*a+int(PANEL[i:i+2],16)*(1-a)) for i in (1,3,5))
        shape=Image.new("L",(213,20),0)
        ImageDraw.Draw(shape).rounded_rectangle((2,4,210,15),3,fill=255)
        frames=[(None,0)]
        frames+=[(0,max(5,2+round(n*44/9))) for n in range(10)]
        frames+=[(1,48+round(n*118/22)) for n in range(23)]
        frames+=[(2,168+round(n*42/9)) for n in range(10)]
        for first,mode in ((51400,"fill"),(51450,"all"),(51500,"active")):
            for j,(zone,end) in enumerate(frames):
                bar=canvas((213,20)); d=ImageDraw.Draw(bar)
                for k,(x,stop,c) in enumerate(zones):
                    lit=mode=="all" or (mode=="active" and k==zone)
                    d.rectangle((x,4,stop,15),fill=c if lit else dim(c))
                    if mode=="fill" and zone is not None and x<=end:
                        d.rectangle((x,4,min(stop,end),15),fill=zones[zone][2])
                im=canvas((213,20)); im.paste(bar,(0,0),shape)
                if zone is not None:
                    tick=ImageDraw.Draw(im)
                    if mode!="fill": tick.rectangle((end-2,0,end+2,19),fill=PANEL)
                    tick.rectangle((end-1,1,end+1,18),fill=WHITE)
                store(z,first+j,im)
        for i in range(3): pic(3+i,947,26+56*i,213,20)
        for j in range(16):
            im=canvas((W,12)); d=ImageDraw.Draw(im)
            if j!=15:
                for n in range(12):
                    c=(GREEN if n<5 else AMBER if n<9 else RED) if n<j else TRACK
                    if j==13: c=RED
                    if j==14: c=TRACK
                    d.rounded_rectangle((n*98,2,min(W-1,n*98+91),9),3,fill=c)
            store(z,51600+j,im)
        pic(6,0,0,W,12)
    for i,(x,y,w,h,align,face) in enumerate(LAYOUT):
        model=110+i
        ET.SubElement(models,"raImageModel",id=str(model))
        component("image",240+i,x,y,w,h,model=str(model))
    ET.SubElement(models,"raImageModel",id="150")
    component("image",280,0,0,W,H,model="150")
    with ZipFile(out/"SupraLink_ALL_Images.zip","a",ZIP_DEFLATED) as z:
        for i in range(len(TAB_ACTIONS)):
            z.write(ART/f"footer-{i}.png",f"{52000+i}.png")
        # The lists with MHD+ or Head unit stats (page_list.h): 52000+10*list+slot.
        for stem,first,extras in FOOTER_SETS:
            for i in range(len(TAB_ACTIONS)+len(extras)):
                z.write(ART/f"{stem}-{i}.png",f"{first+i}.png")
        # Bootmod3 and MG Flasher on the MHD+ tab: their pages' own titles
        # (page_list.h BM3_FOOTER and MG_FOOTER).
        for stem,image,_ in BM3_SETS+MG_SETS:
            z.write(ART/f"{stem}-{BASE_PAGES}.png",f"{image}.png")
    ET.SubElement(models,"raImageModel",id="151")
    component("image",281,0,400,W,46,model="151")
    # The native CID routes drags through the RHMI scene in both display modes.
    ET.SubElement(models, "raGaugeModel", id="4490", modelType="Balance",
                  min="0", max="3", value="1", increment="1")
    ET.SubElement(actions, "raAction", id="4492")

    def body_target(cid, box, action):
        props = component("gauge", cid, *box, widgetName=WIDGET_NAME,
                          model="4490", action=str(action))
        ET.SubElement(props, "property", id="2", value="false")
        return props

    body_target(4491, (0, 0, W, H), 4492)
    write_widget_db(out / "SupraLink_ALL_Widgets.zip")
    for i, action in enumerate(TAB_ACTIONS):
        # Give each icon the full space halfway to its neighbors, including the
        # top and bottom of the selected tab's visible background.
        left = button_left(i, len(TAB_ACTIONS), W) - BUTTON_GAP // 2
        props=component("button",350+i,left,400,BUTTON_WIDTH+BUTTON_GAP,46,
                        action=str(action),selectAction=str(action),text=" ")
        ET.SubElement(props,"property",id="25",value="1")
    add_mhd_tab(component, W)
    add_stats_tab(component, W)
    # A drag can begin on any tile. Each target also retains its own tap action.
    for j,(act,box) in enumerate([(47,(0,20,407,370)),(41,(480,208,214,90)),(42,(480,302,214,90)),
                                  (43,(701,20,471,52)),(44,(701,76,471,52)),(45,(701,132,471,52)),(46,(701,190,471,202))]):
        body_target(320+j, box, act)
    # Temperature hit regions follow the visible readings: the oil temperature
    # row and the coolant and radiator rows of Oil & Cooling, then the Intake cards.
    for j,box in enumerate(((12,188,568,52),(592,80,568,106),(12,7,1148,225),(12,241,567,151))):
        props = body_target(360+j, box, 53)
        ET.SubElement(props,"property",id="3",value="false")
    from fullscreen_art import add_view
    add_view(app)
    add_tire_menus(app)
    # The normal view and the fullscreen overlay share the native Options/Back path.
    ET.SubElement(actions, "hmiAction", id="3710", target="3700")
    ET.SubElement(opts, "button", id="3711", action="3710", text="Units")
    units = ET.SubElement(app.find("hmiStates"), "hmiState", id="3700", parentId="100", text="Units")
    choices = ET.SubElement(units, "components")
    for model, widget, action, name in (("3600", "3720", "56", "Imperial"),
                                        ("3601", "3721", "55", "Metric")):
        ET.SubElement(models, "raBoolModel", id=model)
        ET.SubElement(choices, "radiobutton", id=widget, model=model, action=action, text=name)
    add_developer_menu(app)
    add_limit_menus(app)
    add_display_options(app)
    add_stats_option(app)
    add_tuning(app)
    if len(components) > 60:
        raise ValueError(f"ID6 handles only 60 dashboard components, not {len(components)}")
    order_options(app)
    ET.indent(tree)
    (out/"SupraLink.xml").write_bytes(ET.tostring(tree.getroot(), encoding="utf-8", xml_declaration=True))
    export_topics(out.parent/"topic_atlas.inc",font)
    export_atlas(out.parent/"readout_atlas.inc",font,regular)

def add_developer_menu(app):
    actions = app.find("actions")
    models = app.find("models")
    states = app.find("hmiStates")
    options = states.find("hmiState[@id='100']/optionComponents")
    group = ET.SubElement(options, "button", id="4272", action="4271", text="Developers options")
    developers = ET.SubElement(states, "hmiState", id="4270", parentId="100", text="Developers options")
    ET.SubElement(actions, "hmiAction", id="4271", target=developers.get("id"))
    children = ET.SubElement(developers, "components")
    add_help(app, group, 4330, ("Set the data source,", "stale indicator and", "head unit stats."))

    stale = add_value_checkbox(app, children, "Show STALE")
    add_help(app, stale, 4340, ("Mark a held reading", "STALE until a fresh", "sample arrives or", "the reading expires."))

    # The data source comes first, then the display settings.
    title = "Diagnostic connection"
    ET.SubElement(actions, "hmiAction", id="4151", target="4150")
    connection = ET.Element("button", id="4152", action="4151", text=title)
    children.insert(0, connection)
    ET.SubElement(actions, "raAction", id="4163")
    search = ET.Element("button", id="4173", action="4163", text="Search for gateway")
    children.insert(1, search)
    add_help(app, search, 5400, ("Find ENET gateway.", "Mode stays the same."))
    ET.SubElement(models, "raDataModel", id="5406", modelType="Richtext")
    ET.SubElement(models, "raDataModel", id="5407", modelType="Richtext")
    preview = states.find("hmiState[@id='5401']/components")
    ET.SubElement(preview, "label", id="5404", model="5407")
    ET.SubElement(preview, "label", id="5405", model="5406")
    state = ET.SubElement(states, "hmiState", id="4150", parentId=developers.get("id"), text=title)
    add_help(app, connection, 4350, ("Select the link for", "vehicle readings."))
    items = ET.SubElement(state, "components")
    modes = (("Auto", ("Try MOST first.", "Use ENET if MOST", "is unavailable.")),
             ("MOST only", ("Read vehicle data", "over MOST only.", "Wait if unavailable.")),
             ("ENET only", ("Read vehicle data", "over ENET only.", "Wait if unavailable.")))
    for i, (name, help_lines) in enumerate(modes):
        model = str(4153+i)
        action = str(4160+i)
        ET.SubElement(actions, "raAction", id=action)
        ET.SubElement(models, "raBoolModel", id=model)
        radio = ET.SubElement(items, "radiobutton", id=str(4170+i), model=model, action=action, text=name)
        add_help(app, radio, 4360 + 10 * i, help_lines)


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("out",type=Path); p.add_argument("--font",default="DejaVuSans-Bold.ttf")
    p.add_argument("--regular",default="DejaVuSans.ttf")
    p.add_argument("--profiles",type=Path,default=Path(__file__).with_name("tire_temperature_profiles.json"))
    args=p.parse_args(); build(args.out,args.font,args.regular,args.profiles)
