from __future__ import annotations

import shutil
from pathlib import Path

from docx import Document
from docx.oxml.ns import nsmap, qn


WORK_DIR = Path(r"D:\stm32cubemx\DOCUMENT\RTOS_F4\.taskbook_work")
SOURCE = WORK_DIR / "taskbook_template.docx"
OUTPUT = Path(r"D:\stm32cubemx\DOCUMENT\RTOS_F4\3123002554+电子信息工程23（4）班+傅晓宇+任务书.docx")


def replace_paragraph_text(paragraph, new_text: str) -> None:
    """整段替换时保留全部原文字片段，仅清空不再使用的旧文字。"""
    if not paragraph.text.strip():
        raise ValueError("目标段落为空，无法执行格式保留替换")

    text_nodes = paragraph._p.findall(".//w:t", namespaces=nsmap)
    if not text_nodes:
        raise ValueError("目标段落没有可替换的文字节点")

    text_nodes[0].text = new_text
    if new_text[:1].isspace() or new_text[-1:].isspace():
        text_nodes[0].set(qn("xml:space"), "preserve")
    for node in text_nodes[1:]:
        node.text = ""


def set_cell_text(table, row: int, col: int, new_text: str) -> None:
    """只修改单元格首个段落的正文，保留单元格结构和段落格式。"""
    paragraph = table.cell(row, col).paragraphs[0]
    replace_paragraph_text(paragraph, new_text)


def main() -> None:
    shutil.copyfile(SOURCE, OUTPUT)
    document = Document(OUTPUT)
    paragraphs = document.paragraphs

    title_table = document.tables[0]
    schedule_table = document.tables[1]

    set_cell_text(title_table, 0, 1, "基于鸿蒙和 Pegasus 开发板的智能家居环境监测")

    replace_paragraph_text(
        paragraphs[3],
        (
            "随着物联网和智能家居发展，家庭环境监测对本地实时性、交互便捷性和安全"
            "联动提出了更高要求，现有系统仍存在控制方式单一、近场接入繁琐、状态显示"
            "不直观和异常处置不及时等问题。本设计以 Pegasus 开发板和 LiteOS-M "
            "操作系统为核心，集成 NFC、按键、OLED、光照、温湿度、可燃气体、蜂鸣器及"
            "继电器等模块，实现手机“碰一碰”快速触发、按键本地控制、定时控制、"
            "环境信息显示和自动联动。系统周期采集光照、温湿度及可燃气体数据；"
            "光照低于阈值时自动开启夜灯，气体浓度超限时触发声光告警并切断危险负载，"
            "并通过连续采样、阈值判定和简单滤波提高运行稳定性。设计需完成硬件接口、"
            "任务划分与调度、传感器采集、显示交互、告警联动及整机测试，形成结构清晰、"
            "响应及时、便于演示和扩展的智能家居环境监测原型系统。"
        ),
    )

    work_items = [
        (
            "1.查阅智能家居、LiteOS-M、NFC、环境检测与安全联动资料，分析研究现状"
            "并完成文献综述。"
        ),
        (
            "    2.掌握 Pegasus/Hi3861 硬件接口及 LiteOS-M 任务管理、定时与通信机制，"
            "使用 C 语言完成嵌入式程序设计。"
        ),
        (
            "    3.完成系统总体方案、软硬件设计与联调，实现 NFC/按键控制、定时、"
            "OLED 显示、环境监测、自动照明、气体告警和断电保护。"
        ),
        (
            "    4.完成模块及整机测试，验证响应、采样、显示、告警和断电保护功能，"
            "优化系统并完成毕业设计论文。"
        ),
    ]
    for paragraph, text in zip(paragraphs[5:9], work_items):
        replace_paragraph_text(paragraph, text)

    schedule_items = [
        "查阅智能家居、LiteOS-M、NFC 与传感器联动相关资料，完成需求分析和总体方案",
        "细化 NFC、按键、定时、环境监测、显示告警和断电保护等功能指标",
        "完成 Pegasus/Hi3861 硬件接口、外设选型、电路连接与 LiteOS-M 软件架构设计",
        "实现传感器采集、NFC 与按键交互、OLED 显示、自动照明、气体告警和继电器联动",
        "完成分模块测试与整机联调，整理实验数据并完成论文初稿及相似性检测",
        "根据初审意见完善系统功能与测试内容，完成论文修改稿",
        "准备答辩材料，参加答辩并完成论文终稿与材料归档",
    ]
    for row, text in enumerate(schedule_items, start=1):
        set_cell_text(schedule_table, row, 1, text)

    references = [
        (
            "[1]李苏,何巍.鸿蒙Hi3861 IoT WiFi模组的智能家居设计[J]."
            "单片机与嵌入式系统应用,2022,22(12):80-82+87."
        ),
        (
            "[2]李嘉荣,李妮蓉.基于OpenHarmony的简易智能家居系统[J]."
            "物联网技术,2025,15(19):81-85."
        ),
        (
            "[3]唐军,杜秀君.基于华为LiteOS的远程数据采集系统设计[J]."
            "无线互联科技,2022,19(06):61-62."
        ),
        (
            "[4]廉小亲,安飒,王俐伟,等.智能家居发展及关键技术综述[J]."
            "测控技术,2018,37(11):1-4+15."
        ),
    ]
    for paragraph, text in zip(paragraphs[12:16], references):
        replace_paragraph_text(paragraph, text)

    document.save(OUTPUT)
    print(OUTPUT)


if __name__ == "__main__":
    main()
