"""Add the mandatory network component to the upstream productbuild distribution."""
import sys
from xml.etree import ElementTree as ET


def add_network_choice(distribution, version):
    tree = ET.parse(distribution)
    root = tree.getroot()
    choices = root.find("./choices-outline/line[@choice='default']")
    if choices is None:
        raise ValueError("CrossDesk installer has no default choice group")

    identifier = "local.crossdesk.mesh.network"
    ET.SubElement(choices, "line", choice=identifier)
    choice = ET.SubElement(root, "choice", id=identifier, visible="false")
    ET.SubElement(choice, "pkg-ref", id=identifier)
    ET.SubElement(root, "pkg-ref", id=identifier, version=version).text = "mesh-network.pkg"
    tree.write(distribution, encoding="utf-8", xml_declaration=True)


if __name__ == "__main__":
    add_network_choice(*sys.argv[1:])
