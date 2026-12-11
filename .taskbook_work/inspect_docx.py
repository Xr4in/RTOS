from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path

from docx import Document
from docx.oxml.ns import qn
from docx.table import Table
from docx.text.paragraph import Paragraph


def iter_block_items(parent):
    """按文档中的实际顺序依次产出段落和表格。"""
    if hasattr(parent, "element"):
        parent_elm = parent.element.body
    else:
        parent_elm = parent._tc

    for child in parent_elm.iterchildren():
        if child.tag == qn("w:p"):
            yield Paragraph(child, parent)
        elif child.tag == qn("w:tbl"):
            yield Table(child, parent)


def paragraph_record(paragraph: Paragraph, block_index: int) -> dict:
    runs = []
    for run in paragraph.runs:
        runs.append(
            {
                "text": run.text,
                "bold": run.bold,
                "italic": run.italic,
                "underline": run.underline,
                "font_name": run.font.name,
                "font_size_pt": run.font.size.pt if run.font.size else None,
            }
        )
    return {
        "kind": "paragraph",
        "block_index": block_index,
        "style": paragraph.style.name if paragraph.style else None,
        "text": paragraph.text,
        "runs": runs,
        "alignment": str(paragraph.alignment) if paragraph.alignment is not None else None,
    }


def table_record(table: Table, block_index: int, table_index: int) -> dict:
    rows = []
    for row_index, row in enumerate(table.rows):
        cells = []
        for col_index, cell in enumerate(row.cells):
            cell_paragraphs = []
            for paragraph_index, paragraph in enumerate(cell.paragraphs):
                cell_paragraphs.append(
                    {
                        "paragraph_index": paragraph_index,
                        "style": paragraph.style.name if paragraph.style else None,
                        "text": paragraph.text,
                        "runs": [
                            {
                                "text": run.text,
                                "bold": run.bold,
                                "italic": run.italic,
                                "font_name": run.font.name,
                                "font_size_pt": run.font.size.pt
                                if run.font.size
                                else None,
                            }
                            for run in paragraph.runs
                        ],
                    }
                )
            cells.append(
                {
                    "column_index": col_index,
                    "text": cell.text,
                    "paragraphs": cell_paragraphs,
                }
            )
        rows.append({"row_index": row_index, "cells": cells})
    return {
        "kind": "table",
        "block_index": block_index,
        "table_index": table_index,
        "rows": rows,
    }


def dump_doc(path: Path) -> dict:
    document = Document(path)
    blocks = []
    table_index = 0
    for block_index, block in enumerate(iter_block_items(document)):
        if isinstance(block, Paragraph):
            blocks.append(paragraph_record(block, block_index))
        else:
            blocks.append(table_record(block, block_index, table_index))
            table_index += 1

    sections = []
    for section in document.sections:
        sections.append(
            {
                "start_type": str(section.start_type),
                "orientation": str(section.orientation),
                "page_width_in": section.page_width.inches,
                "page_height_in": section.page_height.inches,
                "margins_in": {
                    "left": section.left_margin.inches,
                    "right": section.right_margin.inches,
                    "top": section.top_margin.inches,
                    "bottom": section.bottom_margin.inches,
                    "header": section.header_distance.inches,
                    "footer": section.footer_distance.inches,
                },
            }
        )

    return {
        "path": str(path.resolve()),
        "sha256": hashlib.sha256(path.read_bytes()).hexdigest().upper(),
        "sections": sections,
        "blocks": blocks,
    }


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("docx", type=Path)
    parser.add_argument("--json", type=Path)
    args = parser.parse_args()

    record = dump_doc(args.docx)
    payload = json.dumps(record, ensure_ascii=False, indent=2)
    if args.json:
        args.json.write_text(payload, encoding="utf-8")
    print(payload)


if __name__ == "__main__":
    main()
