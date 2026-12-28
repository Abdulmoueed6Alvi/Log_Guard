// Shared helpers for the CCP reports (black-and-white text, Times New Roman 12 pt, A4, 1" margins).
const fs = require("fs");
const d = require("docx");
const {
  Document, Packer, Paragraph, TextRun, ImageRun, Table, TableRow, TableCell, WidthType, BorderStyle,
  AlignmentType, HeadingLevel, ShadingType, Header, Footer, PageNumber, LevelFormat, PageBreak, TabStopType,
} = d;

const FONT = "Times New Roman";
const W = 9026; // content width (DXA) for A4 with 1" margins
const BLACK = "000000";

// inline markup: **bold**, *italic*, `code`
function runs(text, base = {}) {
  const out = [];
  const re = /(\*\*[^*]+\*\*|\*[^*]+\*|`[^`]+`)/g;
  let last = 0, m;
  const mk = (t, o) => new TextRun({ text: t, font: FONT, size: base.size || 24, color: BLACK, ...base, ...o });
  while ((m = re.exec(text))) {
    if (m.index > last) out.push(mk(text.slice(last, m.index), {}));
    const s = m[0];
    if (s.startsWith("**")) out.push(mk(s.slice(2, -2), { bold: true }));
    else if (s.startsWith("`")) out.push(mk(s.slice(1, -1), { font: "Consolas", size: (base.size || 24) - 3 }));
    else out.push(mk(s.slice(1, -1), { italics: true }));
    last = m.index + s.length;
  }
  if (last < text.length) out.push(mk(text.slice(last), {}));
  return out;
}

const P = (text, opt = {}) =>
  new Paragraph({
    children: runs(text, opt.run || {}),
    alignment: opt.align || AlignmentType.JUSTIFIED,
    spacing: { after: opt.after ?? 100, before: opt.before ?? 0, line: opt.line ?? 252 },
    keepNext: opt.keepNext,
  });
const H1 = (t) => new Paragraph({ heading: HeadingLevel.HEADING_1, children: [new TextRun({ text: t, font: FONT, bold: true, size: 28, color: BLACK })] });
const H2 = (t) => new Paragraph({ heading: HeadingLevel.HEADING_2, children: [new TextRun({ text: t, font: FONT, bold: true, size: 24, color: BLACK })] });
const bullet = (text, level = 0) =>
  new Paragraph({ children: runs(text), numbering: { reference: "bul", level }, alignment: AlignmentType.JUSTIFIED, spacing: { after: 40, line: 252 } });
const numbered = (text) =>
  new Paragraph({ children: runs(text), numbering: { reference: "num", level: 0 }, alignment: AlignmentType.JUSTIFIED, spacing: { after: 40, line: 252 } });

function caption(text) {
  return new Paragraph({ children: runs(text, { size: 20, italics: false }), alignment: AlignmentType.CENTER, spacing: { before: 40, after: 140 } });
}
function pngSize(path) {
  const b = fs.readFileSync(path);
  return { w: b.readUInt32BE(16), h: b.readUInt32BE(20) };
}
function figure(path, caption_text, widthIn = 6.27) {
  const { w, h } = pngSize(path);
  const wpx = Math.round(widthIn * 96);
  const hpx = Math.round((wpx * h) / w);
  return [
    new Paragraph({
      children: [new ImageRun({ type: "png", data: fs.readFileSync(path), transformation: { width: wpx, height: hpx } })],
      alignment: AlignmentType.CENTER, spacing: { before: 60, after: 0 }, keepNext: true,
    }),
    caption(caption_text),
  ];
}
const border = { style: BorderStyle.SINGLE, size: 4, color: BLACK };
const borders = { top: border, bottom: border, left: border, right: border };

// rows: array of arrays of strings; first row = header.  widths: array of DXA (sum = W)
function table(rows, widths, opt = {}) {
  const fs_ = opt.size || 19;
  const trs = rows.map((r, i) =>
    new TableRow({
      tableHeader: i === 0, cantSplit: true,
      children: r.map((c, j) =>
        new TableCell({
          borders, width: { size: widths[j], type: WidthType.DXA },
          shading: i === 0 ? { fill: "D9D9D9", type: ShadingType.CLEAR, color: "auto" } : undefined,
          margins: { top: 30, bottom: 30, left: 70, right: 70 },
          children: String(c).split("\n").map((line) =>
            new Paragraph({
              children: runs(line, { size: fs_, bold: i === 0 ? true : undefined }),
              alignment: (opt.align && opt.align[j]) || AlignmentType.LEFT, spacing: { after: 0, line: 228 },
            })),
        })),
    }));
  return new Table({ width: { size: W, type: WidthType.DXA }, columnWidths: widths, rows: trs });
}
function tableCaption(text) {
  return new Paragraph({ children: runs(text, { size: 20 }), alignment: AlignmentType.CENTER, spacing: { before: 120, after: 60 }, keepNext: true });
}
const spacer = (after = 80) => new Paragraph({ children: [], spacing: { after } });
function code(lines, size = 16) {
  return lines.map((l, i) =>
    new Paragraph({
      children: [new TextRun({ text: l || " ", font: "Consolas", size, color: BLACK })],
      shading: { fill: "F2F2F2", type: ShadingType.CLEAR, color: "auto" },
      spacing: { after: 0, line: 220, before: i === 0 ? 60 : 0 }, alignment: AlignmentType.LEFT,
    }));
}

function coverPage({ title, subtitle, part, members, extra = [] }) {
  const c = (text, size, bold = false, after = 120) =>
    new Paragraph({ children: [new TextRun({ text, font: FONT, size, bold, color: BLACK })], alignment: AlignmentType.CENTER, spacing: { after } });
  const memberRows = [["Member", "Roll number"], ...members.map((m) => [m[0], m[1]])];
  return [
    c("Complex Computing Problem (CCP): Open-Ended Project", 26, true, 600),
    c("Parallel and Distributed Computing (CS-426), BSCS-VII", 24, false, 900),
    c(title, 36, true, 200),
    c(subtitle, 26, false, 500),
    c(part, 30, true, 700),
    new Table({
      width: { size: 6000, type: WidthType.DXA }, columnWidths: [3600, 2400], alignment: AlignmentType.CENTER,
      rows: memberRows.map((r, i) => new TableRow({
        children: r.map((x, j) => new TableCell({
          borders, width: { size: j ? 2400 : 3600, type: WidthType.DXA },
          shading: i === 0 ? { fill: "D9D9D9", type: ShadingType.CLEAR, color: "auto" } : undefined,
          margins: { top: 60, bottom: 60, left: 100, right: 100 },
          children: [new Paragraph({ children: [new TextRun({ text: x, font: FONT, size: 24, bold: i === 0, color: BLACK })], alignment: AlignmentType.CENTER })],
        })),
      })),
    }),
    spacer(600),
    ...extra.map((e) => c(e, 24, false, 100)),
    new Paragraph({ children: [new PageBreak()] }),
  ];
}

function makeDoc(shortTitle, children) {
  return new Document({
    creator: "CCP group", title: shortTitle,
    styles: {
      default: { document: { run: { font: FONT, size: 24, color: BLACK } } },
      paragraphStyles: [
        { id: "Heading1", name: "Heading 1", basedOn: "Normal", next: "Normal", quickFormat: true,
          run: { font: FONT, size: 28, bold: true, color: BLACK }, paragraph: { spacing: { before: 200, after: 90 }, keepNext: true, keepLines: true, outlineLevel: 0 } },
        { id: "Heading2", name: "Heading 2", basedOn: "Normal", next: "Normal", quickFormat: true,
          run: { font: FONT, size: 24, bold: true, color: BLACK }, paragraph: { spacing: { before: 140, after: 60 }, keepNext: true, keepLines: true, outlineLevel: 1 } },
      ],
    },
    numbering: {
      config: [
        { reference: "bul", levels: [
          { level: 0, format: LevelFormat.BULLET, text: "•", alignment: AlignmentType.LEFT, style: { paragraph: { indent: { left: 400, hanging: 260 } } } },
          { level: 1, format: LevelFormat.BULLET, text: "–", alignment: AlignmentType.LEFT, style: { paragraph: { indent: { left: 800, hanging: 260 } } } }] },
        { reference: "num", levels: [{ level: 0, format: LevelFormat.DECIMAL, text: "%1.", alignment: AlignmentType.LEFT, style: { paragraph: { indent: { left: 400, hanging: 300 } } } }] },
      ],
    },
    sections: [{
      properties: { page: { size: { width: 11906, height: 16838 }, margin: { top: 1440, bottom: 1440, left: 1440, right: 1440, header: 600, footer: 600 } }, titlePage: true },
      headers: {
        default: new Header({ children: [new Paragraph({ children: [new TextRun({ text: shortTitle, font: FONT, size: 18, color: BLACK })], alignment: AlignmentType.RIGHT, border: { bottom: { style: BorderStyle.SINGLE, size: 4, color: BLACK, space: 2 } } })] }),
        first: new Header({ children: [new Paragraph({ children: [] })] }),
      },
      footers: {
        default: new Footer({ children: [new Paragraph({ alignment: AlignmentType.CENTER, children: [
          new TextRun({ children: ["Page ", PageNumber.CURRENT, " of ", PageNumber.TOTAL_PAGES], font: FONT, size: 18, color: BLACK })] })] }),
        first: new Footer({ children: [new Paragraph({ children: [] })] }),
      },
      children,
    }],
  });
}
async function save(doc, path) {
  fs.writeFileSync(path, await Packer.toBuffer(doc));
  console.log("wrote", path);
}
module.exports = { P, H1, H2, bullet, numbered, figure, table, tableCaption, caption, spacer, code, coverPage, makeDoc, save, W, AlignmentType, runs };
