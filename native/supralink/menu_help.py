"""Native ID6 focus previews for dashboard settings."""
from xml.etree import ElementTree as ET


def add_help(app, row, first_id, lines):
    """Bind a focus preview using the same StatePreview model as the dashboard entry."""
    state = ET.SubElement(app.find("hmiStates"), "hmiState", id=str(first_id + 1),
                          text=row.get("text"))
    text = ET.SubElement(state, "components")
    for i, line in enumerate(lines):
        ET.SubElement(text, "label", id=str(first_id + 2 + i), text=line)
    ET.SubElement(app.find("models"), "raPreviewModel", id=str(first_id),
                  modelType="StatePreview", previewState=state.get("id"))
    row.set("previewModel", str(first_id))
