"""Fetch CC0 assets from Poly Haven, retaining their origin. No credentials needed."""
import json, pathlib, urllib.request, urllib.parse, shutil, sys
root=pathlib.Path(__file__).resolve().parent / "assets"
root.mkdir(exist_ok=True)
headers={"User-Agent":"Breachpoint-GameBuild/1.0 (github.com/michaelwork123job-collab/doriax)"}
def fetch(url):
    if urllib.parse.urlsplit(url).scheme!="https":
        raise ValueError("Expected HTTPS")
    return urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=60)
def data(url):
    with fetch(url) as r: return json.load(r)
def download(url,path):
    path.parent.mkdir(parents=True,exist_ok=True)
    with fetch(url) as r, path.open("wb") as f: shutil.copyfileobj(r,f)
    if not path.stat().st_size: raise ValueError("Empty asset")
def pick(entry):
    for res in ("1k","2k"):
        if res in entry:
            for fmt in ("jpg","png"):
                if fmt in entry[res]: return entry[res][fmt]
    raise ValueError("No 1K or 2K raster")
def mapfile(meta, names, path):
    for key in names:
        if key in meta:
            entry=pick(meta[key])
            download(entry["url"], path.with_suffix("."+entry["url"].split(".")[-1].lower()))
            return True
    return False
credits=[]
try:
    meta=data("https://api.polyhaven.com/files/concrete")
    if not mapfile(meta,["diff","diffuse","albedo"],root/"concrete.jpg"):
        raise ValueError("No concrete color map")
    mapfile(meta,["nor_gl","normal_gl"],root/"concrete_normal.jpg")
    credits.append({"asset":"concrete","license":"CC0","source":"https://polyhaven.com/a/concrete"})
except Exception as e: print("Concrete asset unavailable:",e)
try:
    meta=data("https://api.polyhaven.com/files/wooden_crate_01")
    entry=meta["gltf"]["1k"]["gltf"]
    crate=root/"crate";crate.mkdir(exist_ok=True)
    model=crate/"wooden_crate_01.gltf"
    download(entry["url"],model)
    gltf=json.loads(model.read_text(encoding="utf-8"))
    files=entry.get("include",entry.get("includes",{}))
    base=entry["url"].rsplit("/",1)[0]+"/"
    for obj in gltf.get("buffers",[])+gltf.get("images",[]):
        uri=obj.get("uri","")
        if not uri or uri.startswith("data:"):continue
        rel=pathlib.PurePosixPath(urllib.parse.unquote(uri))
        if rel.is_absolute() or ".." in rel.parts or ":" in uri:raise ValueError("Unsafe glTF URI")
        item=files.get(uri) if isinstance(files,dict) else None
        url=item.get("url") if isinstance(item,dict) else None
        download(url or urllib.parse.urljoin(base,uri),crate.joinpath(*rel.parts))
    credits.append({"asset":"wooden_crate_01","license":"CC0","source":"https://polyhaven.com/a/wooden_crate_01"})
except Exception as e:
    print("Crate asset unavailable:",e)
    shutil.rmtree(root/"crate",ignore_errors=True)
(root/"CREDITS.txt").write_text("Powered by Poly Haven\nhttps://polyhaven.com\n"+json.dumps(credits,indent=2),encoding="utf-8")
print("Downloaded assets:",len(credits))
if not credits: sys.exit("No CC0 asset could be downloaded.")
