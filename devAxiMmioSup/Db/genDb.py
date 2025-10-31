#!/usr/bin/env python3

import argparse
import yaml
import sys

parser = argparse.ArgumentParser()
parser.add_argument('-f', required=True, type=str, help='File to parse')
parser.add_argument('-o', type=str, required=True, help='Output db')
args = parser.parse_args()

def generate_record(fp, name: str, desc: dict):
    bits = desc['sizeBits'] if 'sizeBits' in desc else 32
    offset = desc['at']['offset']
    descr = desc['description'][:39] if 'description' in desc else ''
    
    if bits <= 32:
        rt = 'longin' if desc['mode'] == 'RO' else 'longout'
    else:
        print('WARNING: dont know how to handle bits > 32')
        return
    f"""record({rt}, "$(P){name}) {{
        field(DESC, {})
"""
    

db = {}
with open(args.f, 'r') as fp:
    db = yaml.load(fp, yaml.FullLoader)
    
with open(args.o, 'w') as fp:
    fp.write(f'# Generated with: "{" ".join(sys.argv)}"\n')
    fp.write(f'# YamlPath: "{args.f}"\n\n')
    
    for rn, rv in db.items():
        if 'children' in rv:
            for cn, c in rv.items():
                generate_record(fp, cn, c)
