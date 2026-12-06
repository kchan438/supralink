"""Create a SupraLink-compatible app archive from a single native build."""
import argparse
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

FILES={"SupraLink.xml":0o644,"SupraLink.manifest":0o644,"SupraLink_ALL_Images.zip":0o644,
       "libSupraLink.so":0o755,"supralink-collector-qnx":0o755}

def package(folder,dest):
    with ZipFile(dest,"w") as z:
        for name,mode in FILES.items():
            info=ZipInfo("SupraLink/"+name)
            info.create_system=3
            info.external_attr=(0o100000|mode)<<16
            z.writestr(info,(folder/name).read_bytes(),compress_type=ZIP_DEFLATED)
    with ZipFile(dest) as z:
        if z.testzip() is not None: raise ValueError("Incomplete package")
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("folder",type=Path); p.add_argument("zip",type=Path)
    args=p.parse_args(); package(args.folder,args.zip)
