"""Download de fontes CC0 (Poly Haven e ambientCG) com cache local."""
import hashlib
import io
import json
import urllib.request
import zipfile
from pathlib import Path

from PIL import Image

HEADERS = {"User-Agent": "TerraForm-assetbuild/1.0 (game asset pipeline)"}
RES = "1k"


class Cache:
    def __init__(self, root: Path):
        self.root = root

    def _get(self, url: str, dest: Path, md5: str | None = None) -> Path:
        if not dest.exists():
            request = urllib.request.Request(url, headers=HEADERS)
            data = urllib.request.urlopen(request, timeout=120).read()
            if md5 and hashlib.md5(data).hexdigest() != md5:
                raise IOError(f"MD5 divergente: {url}")
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
        return dest

    def _json(self, url: str, dest: Path):
        return json.loads(self._get(url, dest).read_text(encoding="utf8"))

    def authors(self, asset: str) -> str:
        info = self._json(f"https://api.polyhaven.com/info/{asset}", self.root / "ph" / asset / "info.json")
        return ", ".join(info["authors"])

    def ph_texture(self, asset: str) -> dict[str, Image.Image]:
        folder = self.root / "ph" / asset
        files = self._json(f"https://api.polyhaven.com/files/{asset}", folder / "files.json")
        maps = {}
        for key, source in (("color", "Diffuse"), ("normal", "nor_gl"), ("rough", "Rough"), ("height", "Displacement")):
            entry = files[source][RES]["jpg"]
            maps[key] = Image.open(self._get(entry["url"], folder / f"{key}.jpg", entry.get("md5")))
        return maps

    def acg_texture(self, asset: str) -> dict[str, Image.Image]:
        archive = self._get(f"https://ambientcg.com/get?file={asset}_1K-JPG.zip", self.root / "acg" / f"{asset}.zip")
        maps = {}
        with zipfile.ZipFile(archive) as bundle:
            names = bundle.namelist()
            for key, suffix in (("color", "_Color.jpg"), ("normal", "_NormalGL.jpg"),
                                ("rough", "_Roughness.jpg"), ("height", "_Displacement.jpg")):
                match = next((n for n in names if n.endswith(suffix)), None)
                if match:
                    maps[key] = Image.open(io.BytesIO(bundle.read(match)))
        return maps

    def ph_model(self, asset: str) -> Path:
        folder = self.root / "ph" / asset
        files = self._json(f"https://api.polyhaven.com/files/{asset}", folder / "files.json")
        entry = files["gltf"][RES]["gltf"]
        model = self._get(entry["url"], folder / "model" / f"{asset}.gltf", entry.get("md5"))
        base = (folder / "model").resolve()
        for name, item in entry["include"].items():
            target = (base / name).resolve()
            if not target.is_relative_to(base):
                raise IOError(f"caminho suspeito no pacote: {name}")
            self._get(item["url"], target, item.get("md5"))
        return model
