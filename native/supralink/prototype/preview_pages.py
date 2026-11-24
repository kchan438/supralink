"""Render a five-page design review without opening a vehicle or emulator transport.

Run with the supra-can Qt environment: python preview_pages.py SUPRA_CAN_ROOT OUTPUT
"""
import base64
import json
import os
import re
import sys
from pathlib import Path
from unittest.mock import patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
root, output = (Path(arg).resolve() for arg in sys.argv[1:])
output.mkdir(parents=True, exist_ok=True)
sys.path.insert(0, str(root))
from PyQt6.QtCore import Qt, QRect, QRectF
from PyQt6.QtGui import QColor, QFont, QFontDatabase, QImage, QPainter, QPalette, QPen
from PyQt6.QtSvg import QSvgRenderer
from PyQt6.QtWidgets import QApplication
from core.channel_registry import ChannelRegistry
from core.dashboard_config import load_dashboard_pages
from main import register_channels
from ui.screens.topic_screen import TopicScreen
from ui.theme import theme

native = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(native))
from footer_layout import BUTTON_WIDTH, ICON_SIZE, button_left

pages = [
    ("home", "Drive overview", "home"), ("oil-safety", "Oil pressure", "oil"),
    ("cooling-workload", "Engine coolant", "cooling"),
    ("live-data", "Intake / outside air", "air"),
    ("ignition", "Cylinder ignition angles", "ignition"),
]
viewport = QRect(204, 76, 1172, 400)
sample = dict(OIL_PRESSURE=70, OIL_TEMP=105, RPM=5977, COOLANT_TEMP=(201-32)/1.8,
              RADIATOR_OUTLET_TEMP=186, WATER_PUMP_TARGET=160, WATER_PUMP_ACTUAL=156,
              WATER_PUMP_CURRENT=9.8, VEHICLE_SPEED=72, INTAKE_TEMP=148, AMBIENT_TEMP=72,
              INTAKE_MANIFOLD_PRESSURE=14.2, IGN_OUTPUT_ANGLE=11.2, IGN_ACTUAL_ANGLE=10.8,
              IGN_TORQUE_TARGET_ANGLE=12.1)
sample.update({f"IGN_FIRE_ANGLE_CYL_{i}":value for i,value in
               enumerate((10.2,10.4,10.6,10.8,11.0,11.2),1)})

def font(size, bold=False):
    f=QFont("Segoe UI")
    f.setPixelSize(size)
    f.setBold(bold)
    return f

class WideTopic(TopicScreen):
    """Use production cards, formulas, warnings and units in the iDrive content area."""
    def text(self,p,x,y,text,size=12,color="gray",width=740,bold=False):
        # The source lays out some scale labels using spaces at 800px. Anchor
        # them to the corresponding bar positions on the wider iDrive panel.
        ticks=re.split(r" {2,}",str(text))
        if len(ticks)>1:
            positions=[i/(len(ticks)-1) for i in range(len(ticks))]
            if ticks[0]=="VACUUM":
                positions[1]=14.5/37.7
            f=dashboard_font(20,bold)
            p.setFont(f); p.setPen(self.paint_color(color))
            for i,(fraction,label) in enumerate(zip(positions,ticks)):
                anchor=Qt.AlignmentFlag.AlignLeft if i==0 else Qt.AlignmentFlag.AlignRight if i==len(ticks)-1 else Qt.AlignmentFlag.AlignHCenter
                start=x if i==0 else x+fraction*width-(110 if i==len(ticks)-1 else 55)
                p.drawText(QRectF(start,y,110,25),anchor|Qt.AlignmentFlag.AlignTop,label)
            return
        super().text(p,x,y,text,max(20,size),color,width,bold)

    def icon(self,p,name,rect):
        glyph=QImage(str(native/{"oil-warning.svg":"oil-can.png",
                                 "mdi-coolant-temperature.svg":"coolant-thermometer.png"}[name]))
        x,y,w,h=rect
        # Keep the accepted icon proportions through the wider card transformation.
        width=min(w,h*glyph.width()/glyph.height()*400/436*800/1172)
        height=width*1172/800*436/400*glyph.height()/glyph.width()
        p.drawImage(QRectF(x+(w-width)/2,y+(h-height)/2,width,height),glyph)

def dashboard_font(size=13,bold=False):
    f=font(size,bold)
    f.setStretch(round(100*(400/436)/(1172/800)))
    return f

def svg_bytes(icon, color):
    location=root/"ui/assets/icons/navigation"/(icon+".svg")
    return location.read_bytes().replace(b"currentColor",color.encode())

def footer(p,index):
    p.fillRect(QRect(204,476,1172,46),QColor("#060b0f"))
    p.fillRect(QRect(204,476,1172,1),QColor("#23404b"))
    p.setFont(font(19,True)); p.setPen(QColor("#d2e8f8"))
    p.drawText(QRect(210,482,365,37),Qt.AlignmentFlag.AlignVCenter,pages[index][1])
    for i,(_,_,icon) in enumerate(pages):
        x=viewport.x()+button_left(i,len(pages),viewport.width())+(BUTTON_WIDTH-ICON_SIZE)//2
        if i==index:
            p.save(); p.setRenderHint(QPainter.RenderHint.Antialiasing)
            p.setPen(QPen(QColor("#159ac9"),1.3)); p.setBrush(QColor("#0a2b39"))
            p.drawRoundedRect(QRectF(x-14,480,56,38),11,11); p.restore()
        QSvgRenderer(svg_bytes(icon,"#78dfff" if i==index else "#80959e")).render(p,QRectF(x,485,ICON_SIZE,ICON_SIZE))
    p.setPen(QColor("#a4bdca")); p.setFont(font(17))
    p.drawText(QRect(1260,482,110,37),Qt.AlignmentFlag.AlignRight|Qt.AlignmentFlag.AlignVCenter,
               f"{index+1} / {len(pages)}")

def data_uri(path):
    return "data:image/png;base64,"+base64.b64encode(path.read_bytes()).decode()

def render():
    app=QApplication([])
    if os.name=="nt":
        for file in ("segoeui.ttf","segoeuib.ttf"):
            QFontDatabase.addApplicationFont(str(Path(os.environ["WINDIR"])/"Fonts"/file))
    home=QImage(str(root/"build/supralink/icon-update/SupraLink-icon-preview.png"))
    assert home.width()==1440 and home.height()==540
    chrome=home.copy()
    p=QPainter(chrome); p.fillRect(viewport,QColor("black")); p.end()
    chrome.save(str(output/"shell.png"))
    config={page.id:page for page in load_dashboard_pages()}
    registry=ChannelRegistry(); register_channels(registry)
    pal=dict(theme._PALETTES[theme.DARK],surface="#010303",border="#175363",
             background="#000000",accent="#00a9fa",text_secondary="#b7cad9",track="#0d252d")
    with patch.dict(theme._PALETTES,{theme.DARK:pal}), patch.object(theme,"font",dashboard_font), patch("core.config.get",return_value={}), patch("core.config.set"):
        for index,(key,title,_) in enumerate(pages):
            if index==0:
                content=home.copy(viewport)
            else:
                for channel,value in sample.items(): registry.update(channel,value)
                screen=WideTopic(registry,config[key])
                palette=screen.palette(); palette.setColor(QPalette.ColorRole.Window,QColor("black"))
                screen.setPalette(palette); screen.setAutoFillBackground(True)
                screen.resize(viewport.size()); screen.show(); app.processEvents()
                content=screen.grab().toImage(); screen.close()
            content.save(str(output/(key+".png")))
            still=chrome.copy(); painter=QPainter(still)
            painter.drawImage(viewport.topLeft(),content); footer(painter,index); painter.end()
            still.save(str(output/(key+"-screen.png")))
    payload=[dict(key=key,title=title,image=data_uri(output/(key+".png")),
                  icon=svg_bytes(icon,"currentColor").decode()) for key,title,icon in pages]
    html=Path(__file__).with_name("preview.html").read_text(encoding="utf-8")
    html=html.replace("__PAGES__",json.dumps(payload)).replace("__SHELL__",data_uri(output/"shell.png"))
    (output/"SupraLink-five-pages.html").write_text(html,encoding="utf-8")
    # Display all five frames inline; the HTML and individual PNGs retain full size.
    sheet=QImage(1600,948,QImage.Format.Format_RGB32); sheet.fill(QColor("#101419"))
    painter=QPainter(sheet); painter.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform)
    for i,(key,title,_) in enumerate(pages):
        width=760
        x=420 if i==0 else 28+((i-1)%2)*784
        y=14 if i==0 else 332+((i-1)//2)*310
        painter.drawImage(QRect(x,y,width,285),QImage(str(output/(key+"-screen.png"))))
    painter.end(); sheet.save(str(output/"SupraLink-five-pages.png"))

if __name__=="__main__":
    render()
