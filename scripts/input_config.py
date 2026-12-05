#!/usr/bin/env python3
"""Validate per-project PSP-to-web-key mappings and emit a C input profile."""
import argparse
import copy
import json
from pathlib import Path

BUTTONS = {
    'select':'PSP_CTRL_SELECT', 'start':'PSP_CTRL_START', 'up':'PSP_CTRL_UP',
    'right':'PSP_CTRL_RIGHT', 'down':'PSP_CTRL_DOWN', 'left':'PSP_CTRL_LEFT',
    'l':'PSP_CTRL_LTRIGGER', 'r':'PSP_CTRL_RTRIGGER', 'triangle':'PSP_CTRL_TRIANGLE',
    'circle':'PSP_CTRL_CIRCLE', 'cross':'PSP_CTRL_CROSS', 'square':'PSP_CTRL_SQUARE',
}
SEMANTICS = {
    'none':'INPUT_KEY_NONE', 'menu':'INPUT_KEY_MENU', 'action':'INPUT_KEY_ACTION',
    'cancel':'INPUT_KEY_CANCEL', 'up':'INPUT_KEY_UP', 'down':'INPUT_KEY_DOWN',
    'left':'INPUT_KEY_LEFT', 'right':'INPUT_KEY_RIGHT', 'page_up':'INPUT_KEY_PAGE_UP',
    'page_down':'INPUT_KEY_PAGE_DOWN', 'start':'INPUT_KEY_START', 'select':'INPUT_KEY_SELECT',
}
DIRECTIONS = ('up','down','left','right')
DEFAULT_CONFIG = {
    'analog_deadzone': 18,
    'pointer_click': 'cross',
    'analog': {'up':'ArrowUp','down':'ArrowDown','left':'ArrowLeft','right':'ArrowRight'},
    'bindings': [
        {'button':'cross','key':'z','semantic':'action'},
        {'button':'circle','key':'x','semantic':'cancel'},
        {'button':'square','key':'a','semantic':'none'},
        {'button':'triangle','key':'s','semantic':'none'},
        {'button':'up','key':'ArrowUp','semantic':'up'},
        {'button':'down','key':'ArrowDown','semantic':'down'},
        {'button':'left','key':'ArrowLeft','semantic':'left'},
        {'button':'right','key':'ArrowRight','semantic':'right'},
        {'button':'l','key':'q','semantic':'page_up'},
        {'button':'r','key':'e','semantic':'page_down'},
        {'button':'start','key':'Enter','semantic':'menu'},
        {'button':'select','key':'Tab','semantic':'select'},
    ],
}

def validate_web_key(value, where):
    if not isinstance(value, str) or not value:
        raise ValueError(f'{where} must be a non-empty KeyboardEvent.key string')
    raw=value.encode('utf-8')
    if len(raw)>15 or any(c<0x20 or c==0x7f for c in raw):
        raise ValueError(f'{where} must be at most 15 UTF-8 bytes and contain no control characters')
    return value

def parse_config(path=None):
    data=copy.deepcopy(DEFAULT_CONFIG) if path is None else json.loads(Path(path).read_text(encoding='utf-8'))
    if not isinstance(data,dict) or set(data)!={'analog_deadzone','pointer_click','analog','bindings'}:
        raise ValueError('top-level fields must be analog_deadzone, pointer_click, analog, bindings')
    dz=data['analog_deadzone']
    if isinstance(dz,bool) or not isinstance(dz,int) or not 0<=dz<=127:
        raise ValueError('analog_deadzone must be an integer from 0 through 127')
    click=data['pointer_click']
    if not isinstance(click,str) or (click!='none' and click not in BUTTONS):
        raise ValueError('pointer_click must be none or a supported PSP button')
    analog=data['analog']
    if not isinstance(analog,dict) or set(analog)!=set(DIRECTIONS):
        raise ValueError('analog must map exactly up/down/left/right to web key strings')
    for direction in DIRECTIONS: validate_web_key(analog[direction],f'analog.{direction}')
    bindings=data['bindings']
    if not isinstance(bindings,list) or len(bindings)>16:
        raise ValueError('bindings must be an array with at most 16 entries')
    seen=set()
    for i,entry in enumerate(bindings):
        if not isinstance(entry,dict) or set(entry)!={'button','key','semantic'}:
            raise ValueError(f'bindings[{i}] must contain exactly button, key, and semantic')
        if not isinstance(entry['button'],str) or entry['button'] not in BUTTONS:
            raise ValueError(f'bindings[{i}].button is unknown')
        if not isinstance(entry['semantic'],str) or entry['semantic'] not in SEMANTICS:
            raise ValueError(f'bindings[{i}].semantic is unknown')
        validate_web_key(entry['key'],f'bindings[{i}].key')
        if entry['button'] in seen: raise ValueError(f'duplicate button binding: {entry["button"]}')
        seen.add(entry['button'])
    return data

def c_string(value: str) -> str:
    return '"'+''.join(f'\\{b:03o}' for b in value.encode('utf-8'))+'"'

def render_header(data: dict) -> str:
    lines=['#ifndef WEB2PSP_INPUT_PROFILE_H','#define WEB2PSP_INPUT_PROFILE_H','#include <string.h>',
           'static void web2psp_configure_input(InputProfile *p) {',
           '    input_profile_default(p, 480, 272);',
           f'    p->analog_deadzone = {data["analog_deadzone"]};',
           '    p->pointer_click_mask = '+('0' if data['pointer_click']=='none' else BUTTONS[data['pointer_click']])+';']
    for d in DIRECTIONS:
        lines.append(f'    strcpy(p->analog_{d}_key, {c_string(data["analog"][d])});')
    lines.append(f'    p->binding_count = {len(data["bindings"])};')
    for i,e in enumerate(data['bindings']):
        lines += [f'    p->bindings[{i}].button_mask = {BUTTONS[e["button"]]};',
                  f'    p->bindings[{i}].key = {SEMANTICS[e["semantic"]]};',
                  f'    strcpy(p->bindings[{i}].key_name, {c_string(e["key"])});']
    lines += ['}', '#endif', '']
    return '\n'.join(lines)

def main() -> None:
    ap=argparse.ArgumentParser()
    ap.add_argument('--project-input',type=Path,required=True)
    ap.add_argument('--out',type=Path,required=True)
    a=ap.parse_args()
    source=a.project_input if a.project_input.is_file() else None
    try:data=parse_config(source)
    except (OSError,UnicodeError,json.JSONDecodeError,ValueError) as e:raise SystemExit(f'Invalid input configuration {source}: {e}')
    a.out.write_text(render_header(data),encoding='ascii')
    print(f'Input profile: {source if source else "built-in defaults"}')

if __name__=='__main__':main()
