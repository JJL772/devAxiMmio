#!/usr/bin/env python3

import argparse
import yaml
import sys

parser = argparse.ArgumentParser()
parser.add_argument('-f', required=True, type=str, help='File to parse')
parser.add_argument('-o', type=str, required=True, help='Output db')
args = parser.parse_args()

def generate_record(fp, name: str, desc: dict):
    bits = desc['bitSize']
    offset = desc['offset']
    bitOffset = desc['bitOffset'] if 'bitOffset' in desc else 0
    mode = desc['mode']

    if bits <= 32:
        rt = 'longin' if mode == 'RO' else 'longout'
    elif bits <= 64:
        rt = 'int64in' if mode == 'RO' else 'int64out'
    else:
        print('WARNING: dont know how to handle this many bits')
        return
    fp.write(f"""record({rt}, "$(P){name}") {{
    field(DESC, "{desc["desc"][:39] if "desc" in desc else ''}")
    field(DTYP, "devAxiMmio")
    field(EGU, "{desc["units"] if "units" in desc else ''}")
    field(SCAN, "1 second")
    field({"INP" if mode == "RO" else "OUT"}, "@base=$(B),reg=$(REG),off={offset},bits={bits},bitOff={bitOffset}")
}}
""")
    

db = {}
with open(args.f, 'r') as fp:
    db = yaml.load(fp, yaml.FullLoader)
    
with open(args.o, 'w') as fp:
    fp.write(f'# Generated with: "{" ".join(sys.argv)}"\n')
    fp.write(f'# YamlPath: "{args.f}"\n\n')
    
    for r in db['registers']:
        generate_record(fp, r['name'], r)
