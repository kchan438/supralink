"""Export only static artwork and layout geometry from the approved Qt pages."""
from preview_pages import *
from PyQt6.QtGui import QFontMetricsF

class NativeArtwork(WideTopic):
    def record(self, p, kind, key, x, y, width, size=0, low=0, high=0):
        card = p.device()
        sx, sy = card.width()/card.design_rect.width(), card.height()/card.design_rect.height()
        row = (kind, key, round(card.x()+x*sx), round(card.y()+y*sy), round(width*sx),
               round(size*sy), low, high)
        if row not in self.slots:
            self.slots.append(row)

    def value(self,p,x,y,key,size=46,width=350,signed=False,color=None):
        self.record(p,"value",key,x,y,width,size)

    def bar(self,p,x,y,width,key,low=None,high=None,marker=None,color="blue"):
        self.record(p,"bar",key,x,y,width,8,low,high)
        super().bar(p,x,y,width,key,low,high,marker,color)

    def thermal(self,p,x,y,width,key,low,cold,hot,high):
        self.record(p,"thermal",key,x,y,width,12,cold,hot)
        super().thermal(p,x,y,width,key,low,cold,hot,high)

    def text(self,p,x,y,text,size=12,color="gray",width=740,bold=False):
        if text=="Awaiting readings":
            self.record(p,"status","OIL_PRESSURE_MARGIN",x,y,width,21)
        elif text=="—":
            self.record(p,"delta","IGN_FIRE_ANGLE_CYL_"+str(1+int((x-20)/125)),x,y,width,21)
        elif text=="VACUUM                 0                 PRESSURE":
            self.record(p,"signedbar","INTAKE_MANIFOLD_PRESSURE",x,116,width,8,-14.5,23.2)
            super().text(p,x,y,text,size,color,width,bold)
        elif self.page.id=="live-data" and y==210:
            self.record(p,"scale", "AMBIENT_TEMP",x,y,width,21,round(float(text.split("°")[0])),0)
        else:
            super().text(p,x,y,text,size,color,width,bold)

def export():
    app=QApplication([])
    if os.name=="nt":
        for filename in ("segoeui.ttf","segoeuib.ttf"):
            assert QFontDatabase.addApplicationFont(str(Path(os.environ["WINDIR"])/"Fonts"/filename))>=0
    config={page.id:page for page in load_dashboard_pages()}
    registry=ChannelRegistry()
    register_channels(registry)
    palette=dict(theme._PALETTES[theme.DARK],surface="#010303",border="#175363",
                 background="#000000",accent="#00a9fa",text_secondary="#b7cad9",track="#0d252d")
    layouts=[]
    with patch.dict(theme._PALETTES,{theme.DARK:palette}), patch.object(theme,"font",dashboard_font), patch("core.config.get",return_value={}), patch("core.config.set"):
        tabs = pages + [("g-meter", "G Meter", "dynamics")]
        for i,(key,_,_) in enumerate(tabs):
            image=QImage(1440,540,QImage.Format.Format_ARGB32)
            image.fill(Qt.GlobalColor.transparent)
            p=QPainter(image); footer(p,i,tabs); p.end()
            assert image.copy(204,476,1172,46).save(str(output/f"footer-{i}.png"))
            if not i or key=="g-meter": continue
            screen=NativeArtwork(registry,config[key])
            screen.slots=[]
            pal=screen.palette(); pal.setColor(QPalette.ColorRole.Window,QColor("black"))
            screen.setPalette(pal); screen.setAutoFillBackground(True)
            screen.resize(viewport.size()); screen.show(); app.processEvents()
            assert screen.grab().save(str(output/f"page-{i}.png"))
            layouts.append(screen.slots); screen.close()
    (output/"layout.json").write_text("[\n"+",\n".join(" [\n"+",\n".join("  "+json.dumps(slot) for slot in page)+"\n ]" for page in layouts)+"\n]\n",newline="\n")

if __name__=="__main__":
    export()
