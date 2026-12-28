"""Turn the web pages and the GPU kernel into C++ string chunks (src/*.inc)."""
import os
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

def embed(src, dst, name, html=True):
    s = open(os.path.join(R, *src.split("/")), encoding="utf-8").read()
    if html:
        k = s.find("<script>")
        s = "".join(c if ord(c) < 128 else f"&#{ord(c)};" if i < k else f"\\u{ord(c):04x}" for i, c in enumerate(s))
    with open(os.path.join(R, "src", dst), "w", newline="\n") as f:
        f.write(f"// generated from {src}, do not edit\nstatic const char* const {name}[] = {{\n")
        for i in range(0, len(s), 8000): f.write('R"LGD(' + s[i:i + 8000] + ')LGD",\n')
        f.write("nullptr};\n")
    print("embedded", src, len(s), "bytes")

embed("web/dashboard.html", "dashboard_html.inc", "DASHBOARD_HTML")
embed("web/panel.html", "panel_html.inc", "PANEL_HTML")
embed("src/gpu_kernel.cu", "gpu_kernel.inc", "GPU_KERNEL", False)
