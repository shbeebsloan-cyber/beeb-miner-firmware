"""Packs one of the miner's web pages into a single .gz: python3 build.py <page.html> <out.gz>
{{img:name}} becomes the picture name.png from this folder. Run by main/CMakeLists.txt."""
import base64, gzip, pathlib, re, sys
here = pathlib.Path(__file__).parent
page = pathlib.Path(sys.argv[1]).read_text(encoding='utf-8')
page = re.sub(r'\{\{img:(\w+)\}\}', lambda m: 'data:image/png;base64,' + base64.b64encode((here / f'{m[1]}.png').read_bytes()).decode(), page)
assert '{{' not in page, 'unknown {{ }} in page'
pathlib.Path(sys.argv[2]).write_bytes(gzip.compress(page.encode(), 9, mtime=0))
