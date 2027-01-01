#!/usr/bin/env python3
"""把 LivePen.exe 和說明打包成免安裝 zip，並寫出 SHA-256。用法：package.py <LivePen.exe>"""
import getpass, hashlib, os, pathlib, re, sys, zipfile

root = pathlib.Path(__file__).resolve().parent.parent
exe = pathlib.Path(sys.argv[1]).read_bytes()
version = re.search(r"project\(LivePen VERSION ([\d.]+)", (root / "CMakeLists.txt").read_text("utf-8"))[1]
name = f"LivePen-Windows-{version}-x64-preview"

# 執行檔不可含有本機路徑或使用者名稱
for word in {os.path.expanduser("~"), os.path.expanduser("~").replace("\\", "/"), str(root), root.as_posix(), "/Users/", "C:\\Users\\", getpass.getuser()}:
    if any(word.lower().encode(e) in exe.lower() for e in ("utf-8", "utf-16le")):
        sys.exit("執行檔含有本機路徑或使用者名稱，停止打包")


def text(path):  # 純文字版不附圖片，也讓舊版記事本能正確顯示中文
    s = re.sub(r"!\[.*?\]\(.*?\)\n\n", "", path.read_text("utf-8"))
    return ("\ufeff" + s.replace("\n", "\r\n")).encode("utf-8")


dist = root / "dist"
dist.mkdir(exist_ok=True)
out = dist / f"{name}.zip"
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for path, data in {
        "LivePen.exe": exe,
        "README.txt": text(root / "docs/使用說明.md"),
        "CHECKLIST.txt": text(root / "docs/實機確認清單.md"),
        "LICENSE.txt": text(root.parent / "LICENSE"),
    }.items():
        i = zipfile.ZipInfo(f"{name}/{path}", (2027, 1, 1, 0, 0, 0))
        i.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(i, data)
digest = hashlib.sha256(out.read_bytes()).hexdigest()
(dist / f"{name}.zip.sha256").write_bytes(f"{digest}  {name}.zip\n".encode())
sys.stdout.reconfigure(encoding="utf-8")
print(f"{digest}  {name}.zip  {out.stat().st_size} bytes（LivePen.exe {len(exe)} bytes）")
