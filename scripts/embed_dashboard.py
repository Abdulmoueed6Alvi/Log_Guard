"""Turn web/dashboard.html into src/dashboard_html.inc (C++ string chunks)."""
import os
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
s = open(os.path.join(R, "web", "dashboard.html"), encoding="utf-8").read()
s = "".join(c if ord(c) < 128 else f"&#{ord(c)};" if s.find("<script>") > i else f"\\u{ord(c):04x}" for i, c in enumerate(s))
with open(os.path.join(R, "src", "dashboard_html.inc"), "w", newline="\n") as f:
    f.write("// generated from web/dashboard.html, do not edit\nstatic const char* const DASHBOARD_HTML[] = {\n")
    for i in range(0, len(s), 8000):
        f.write('R"LGD(' + s[i:i + 8000] + ')LGD",\n')
    f.write("nullptr};\n")
print("embedded", len(s), "bytes")
s = open(os.path.join(R, "src", "gpu_kernel.cu"), encoding="utf-8").read()
with open(os.path.join(R, "src", "gpu_kernel.inc"), "w", newline="\n") as f:
    f.write("// generated from src/gpu_kernel.cu, do not edit\nstatic const char* const GPU_KERNEL[] = {\n")
    for i in range(0, len(s), 8000):
        f.write('R"LGD(' + s[i:i + 8000] + ')LGD",\n')
    f.write("nullptr};\n")
