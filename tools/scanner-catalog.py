"""Prepare offline scanner assets from reviewed reference tables. No vehicle access."""
from html import unescape
import hashlib
from pathlib import Path
import re
from urllib.request import urlopen

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build/scanner"
DATA = ROOT / "installer/cmd/scanner/data"
BUILD.mkdir(parents=True, exist_ok=True)
DATA.mkdir(parents=True, exist_ok=True)

def table(name, path, digest, count):
    cached = BUILD / (name + ".html")
    if cached.is_file():
        body = cached.read_bytes()
    else:
        with urlopen("https://thesecretingredient.neocities.org/bmw/" + path + "/", timeout=20) as response:
            body = response.read()
    if hashlib.sha256(body).hexdigest().upper() != digest:
        raise ValueError(f"{name} reference changed. Review the table before updating the scanner.")
    cached.write_bytes(body)
    rows = [[unescape(x).strip() for x in re.findall(r"<td>(.*?)</td>", row)]
            for row in re.findall(r"<tr>(<td>0x.*?)</tr>", body.decode("utf-8"))]
    if len(rows) != count or any("\t" in x or "\n" in x for row in rows for x in row):
        raise ValueError(name)
    return rows

dme = table("dme","dme/b58","5CBC9E875C5E3CC41DBF6690CA1C5757C3EBE38D68689ED5732670C19B70C226",543)
obd = table("obd","obd/g29","82D554CF936D3196F13ACA2BF03AC19E348C98CB2C521F87B682775A9F87FFB2",39)
can = table("can","can/g29","2CF70C8B55E63431307E342F67213C0FAB28394EBC448F626D13842949092FC8",33)
fields = []
for code,name,unit,start,width,mul,div,add in obd:
    # The OBD table counts the CAN length byte. 67 and 68 also carry a presence mask.
    offset = int(start)-3 + int(code in ("0x67","0x68"))
    fields.append(("01"+code[2:],name,unit,str(offset),width,"unsigned",mul,div,add))
for code,name,unit,typ,mul,div,add in dme:
    sign,kind = typ.split()
    fields.append(("22"+code[2:],name,unit,"0",{"char":"1","int":"2","long":"4"}[kind],sign,mul,div,add))
keys = {f[0] if f[0].startswith("22") else "0100"+f[0][2:] for f in fields}
if len(keys)!=578 or not all(re.fullmatch(r"(22|0100)[A-F0-9]+",k) and len(k)==6 for k in keys):
    raise ValueError("Unexpected request list")
allowlist = "".join(f"0x{k},\n" for k in sorted(keys)).encode("ascii")
# Keep the bundled reader and its compiled allowlist in sync with Windows builds.
if hashlib.sha256(allowlist).hexdigest() != "f1766b617c4e1247bdfa7dfdec87c8439a84a674e91159d5d466efe724f18618":
    raise ValueError("Request list changed. Review the reads and rebuild the bundled MOST helper.")
(BUILD/"requests.inc").write_bytes(allowlist)
for name,rows in [("fields",fields),("can",can)]:
    (DATA/(name+".tsv")).write_text("".join("\t".join(r)+"\n" for r in rows),encoding="utf-8",newline="\n")
print("Catalog verified. 578 read requests, 582 measurements, 33 PT-CAN references.")
