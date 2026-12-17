#!/usr/bin/env python3
# Ultrawide only; the launcher (app/src/aspect_ui.cpp) also handles 16:10.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Ultrawide UI layouts from the user's own game files (reference implementation of the launcher's AspectUi).

The game's UI is laid out for 16:9. For a wider picture every layout is squeezed horizontally by s = (16/9) / aspect (its root
pane's x scale), so that the renderer can stretch the whole UI layer across the wide picture (KARTRECOMP_UI_WIDE=1) and it keeps
its shape; full-screen backgrounds and fades are widened back by 1/s so they still fill the screen, and the race HUD's corner
pieces (position, item box, coins, lap, timer) are moved outwards by 1/s so they sit at the edges. The pane list follows the
community MK8D-AAR tool's choices (pane names are the game's; layouts are the hashed names the game's archives use).

    aspect_ui.py <vanilla UI/cmn dir> <aspect, e.g. 2.3704 or 64:27> <out romfs dir>
"""
import os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'ctgp'))
from sarc import Sarc  # noqa: E402

# Layouts whose root pane is NOT squeezed.
NO_ROOT_SQUEEZE = {'b061c76e', '904e307e', '5078a7b0', 'c1e2251e', '79edb528', '1ef48ed7'}
# Root pane also widened vertically by 1/s (menu background, loading screen).
ROOT_STRETCH_Y = {'cc5d377a', 'b291a57f'}
# Scenes the engine draws 16:9 keep the game's own layouts: the title screen's demo race (rc_TitleSceneWait, rc_Page_TitleRace)
# and the award replay (rc_Page_RaceReplay_Award, rc_HighlightAward), filmed by replay cameras that keep the 16:9 projection.
# Everything else in race.sarc (HUD, results, pause, highlight reel) is seen over the wide race camera and is squeezed.
# The award coin (rc_HighlightAward_00, 978ee6e3) is squeezed: the award replay behind it is a wide frame now.
KEEP_16_9 = {'8c72b105', '10ae858e', 'c16f811f'}
# Archives whose layouts are adapted for ultrawide: only the race's. Mario Kart TV (tv.sarc) plays its replays with 16:9 replay
# cameras, so the engine draws those frames 16:9 in the middle and its HUD keeps the game's layouts.
WIDE_ARCHIVES = {'race.sarc'}
# (layout, pane, field, 's' or 'inv'): set the field to s or 1/s.
SET = [
    ('b061c76e', 'N_Pause_00', 'sx', 's'), ('b061c76e', 'N_All_00', 'sx', 's'),
    ('4141b313', 'RootPane', 'sx', 's'), ('64f64f62', 'RootPane', 'sx', 's'), ('0468a66a', 'RootPane', 'sx', 's'),
    ('196a863d', 'RootPane', 'sx', 's'), ('196a863d', 'N_Logo_01', 'sx', 's'), ('196a863d', 'N_Logo_00', 'sx', 's'),
    ('196a863d', 'N_All_01', 'sy', 'inv'),
    ('196a863d', 'N_CheckBG_00', 'sx', 'inv'), ('196a863d', 'N_CheckBG_00', 'sy', 'inv'),
    ('196a863d', 'P_Black_BG_00', 'sx', 'inv'), ('196a863d', 'P_Black_BG_00', 'sy', 'inv'),
    ('196a863d', 'P_BG_02', 'sx', 'inv'), ('196a863d', 'P_BG_02', 'sy', 'inv'),
    ('ca612e43', 'L_Fade_00', 'sx', 'inv'), ('b061c76e', 'L_Fade_00', 'sx', 'inv'), ('a136fd7c', 'L_Fade_00', 'sx', 'inv'),
    ('639520ee', 'L_Fade_00', 'sx', 'inv'), ('fe743133', 'P_BG_00', 'sx', 'inv'),
    ('cc5d377a', 'P_BlueBG_00', 'sx', 'inv'), ('cc5d377a', 'P_Sparkle_00', 'sx', 'inv'), ('cc5d377a', 'P_Monogram_00', 'sx', 'inv'),
    ('cc5d377a', 'N_TitelePicAll_00', 'sx', 'inv'), ('cc5d377a', 'P_TiteleBGBack_00', 'sy', 'inv'),
    ('cc5d377a', 'P_TiteleBG_00', 'sy', 'inv'), ('cc5d377a', 'P_TiteleBG_01', 'sy', 'inv'),
    ('61e313d5', 'N_All_00', 'sx', 'inv'), ('61e313d5', 'N_All_00', 'sy', 'inv'),
    ('9a7a5a0e', 'N_Capture_00', 'sx', 'inv'), ('9a7a5a0e', 'N_Capture_01', 'sx', 'inv'),
    ('9a7a5a0e', 'N_Capture_00', 'sy', 'inv'), ('9a7a5a0e', 'N_Capture_01', 'sy', 'inv'),
    ('46305bab', 'P_BG_00', 'sx', 'inv'),  # common.sarc cm_Window_00 (dialog): its dimmer keeps the full width
    ('44e1a771', 'N_Capture_00', 'sx', 'inv'), ('44e1a771', 'N_Capture_00', 'sy', 'inv'),
    # race.sarc rc_HighlightAward_00 (award coin): full-screen blur, black-out and cinematic bars keep the width
    ('978ee6e3', 'P_Blur_00', 'sx', 'inv'), ('978ee6e3', 'P_BlurMask_00', 'sx', 'inv'), ('978ee6e3', 'P_BlackOutBG_00', 'sx', 'inv'),
    ('978ee6e3', 'P_CinematicsPtn_Up', 'sx', 'inv'), ('978ee6e3', 'P_CinematicsPtn_Ud', 'sx', 'inv'),
]
# Panes moved outwards: their x position times 1/s (HUD pieces to the corners, title and menu pieces to match the wide background).
SPREAD = {
    '196a863d': ['N_LensFlare_00', 'N_All_01'],
    'ca612e43': ['L_RaceNum_00', 'L_BtTimer_Ml', 'N_BtInfoView_01', 'N_BtInfoView_00', 'L_BtStartRule_00', 'L_BtKeidoroWantedPos00',
                 'L_BtTeamScore_00', 'L_ShineScore_00'],
    'b061c76e': ['L_BtScore_00', 'L_BtCoinCount_00', 'L_BtKeidoroCoin_00', 'L_Alarm_00', 'L_Alarm_01', 'N_ItemBoxPos_00', 'L_ItemBox_00',
                 'L_Rank_00', 'L_LapCoin_00'],
    'a136fd7c': ['N_BtScore_MlTeamPos_00', 'L_BtCoinCount_00', 'L_BtKeidoroCoin_00', 'L_BtStartRule_00'],
    '639520ee': ['N_BtScore_MlTeamPos_00', 'L_BtCoinCount_00', 'L_BtKeidoroCoin_00', 'L_BtStartRule_00'],
    '4141b313': ['N_All_00'],
    'cc5d377a': ['N_Single_00', 'N_Multi_00', 'N_Multi_Open_00', 'N_Multi_Open_01', 'N_Multi_Open_02', 'N_Multi_Open_03', 'N_Multi_Open_04',
                 'N_Single_Open_00', 'N_Single_Open_01', 'N_Single_Open_02', 'N_Single_Open_03', 'N_Single_Open_04', 'N_Online_00',
                 'N_LocalCommun_00', 'N_Record_00', 'N_amiibo_00', 'N_MKTV_00', 'N_Html_00', 'N_LABO_00', 'N_DLC_00', 'N_Sound_00',
                 'P_BoardShM_00', 'P_BoardShL_00', 'W_BoardBlur_M_00', 'W_BoardBlur_L_00', 'P_Sparkle_01', 'P_Monogram_01',
                 'P_Monogram_02', 'P_Sparkle_02'],
    '9a7a5a0e': ['N_PressABtn_00', 'N_Logo_00'],
    '6ec7bb3c': ['N_Btn_00'],
    '44e1a771': ['N_Board_00', 'N_Single_00', 'N_Multi_00'],
}
PANE_SECTIONS = {b'pan1', b'pic1', b'txt1', b'wnd1', b'bnd1', b'prt1', b'scr1', b'ali1'}
FIELD = {'tx': 0x20, 'ty': 0x24, 'sx': 0x38, 'sy': 0x3C}  # from the pane name (section + 0x0C)


def panes(blyt):
    """Pane name -> offset of the name, for every pane section of a BFLYT (first one wins)."""
    out = {}
    if blyt[:4] != b'FLYT':
        return out
    hdr = struct.unpack_from('<H', blyt, 6)[0]
    count = struct.unpack_from('<H', blyt, 0x10)[0]
    pos = hdr
    for _ in range(count):
        if pos + 8 > len(blyt):
            break
        magic, size = bytes(blyt[pos:pos + 4]), struct.unpack_from('<I', blyt, pos + 4)[0]
        if magic in PANE_SECTIONS:
            name = bytes(blyt[pos + 0x0C:pos + 0x24]).split(b'\0')[0].decode('ascii', 'replace')
            out.setdefault(name, pos + 0x0C)
        if size < 8:
            break
        pos += size
    return out


def patch_layout(key, blyt, s):
    b = bytearray(blyt)
    p = panes(b)
    def put(pane, field, value):
        if pane in p:
            struct.pack_into('<f', b, p[pane] + FIELD[field], value)
    def get(pane, field):
        return struct.unpack_from('<f', b, p[pane] + FIELD[field])[0]
    # Drawn 16:9 by the engine (results, replay cameras): unchanged (race.sarc only, see main).
    if key in KEEP_16_9:
        return bytes(b)
    if key not in NO_ROOT_SQUEEZE:
        put('RootPane', 'sx', s)
    if key in ROOT_STRETCH_Y:
        put('RootPane', 'sy', 1 / s)
    for k, pane, field, v in SET:
        if k == key and pane in p:
            val = s if v == 's' else 1 / s
            put(pane, field, -val if get(pane, field) < 0 else val)  # a mirrored pane keeps its sign
    for pane in SPREAD.get(key, []):
        if pane in p:
            put(pane, 'tx', get(pane, 'tx') / s)
    return bytes(b)


def yaz0_decode(b):
    if b[:4] != b'Yaz0':
        return b
    n = struct.unpack('>I', b[4:8])[0]
    out = bytearray(); i = 16
    while len(out) < n:
        code = b[i]; i += 1
        for _ in range(8):
            if len(out) >= n:
                break
            if code & 0x80:
                out.append(b[i]); i += 1
            else:
                b1, b2 = b[i], b[i + 1]; i += 2
                dist = ((b1 & 0xF) << 8 | b2) + 1
                cnt = b1 >> 4
                if cnt == 0:
                    cnt = b[i] + 0x12; i += 1
                else:
                    cnt += 2
                for _ in range(cnt):
                    out.append(out[-dist])
            code <<= 1
    return bytes(out)


def yaz0_store(data):
    """Valid Yaz0 without matches (every byte a literal): the reference tool keeps it simple; the launcher compresses."""
    out = bytearray(b'Yaz0' + struct.pack('>I', len(data)) + b'\0' * 8)
    for i in range(0, len(data), 8):
        chunk = data[i:i + 8]
        out.append(0xFF)
        out += chunk
    return bytes(out)


def sarc_members(raw):
    """(key, start, end) of every member of a little-endian SARC: key = its name, or the 8-digit hash when it has none."""
    hdr, bom, size, data_off = struct.unpack_from('<HHII', raw, 4)
    _, count, _ = struct.unpack_from('<HHI', raw, 0x18)
    pos = 0x20 + 16 * count
    names_off = pos + 8
    out = []
    for i in range(count):
        h, attr, start, end = struct.unpack_from('<IIII', raw, 0x20 + 16 * i)
        if attr >> 24 == 1:
            noff = names_off + (attr & 0xFFFFFF) * 4
            key = raw[noff:raw.index(b'\0', noff)].decode()
        else:
            key = f'{h:08x}'
        out.append((key, data_off + start, data_off + end))
    return out


DIALOG_KEYS = {'46305bab'}  # common.sarc: only the dialog window (quit confirmation over the wide race picture)


def patch_szs(data, s, stats, only=None):
    """A layout archive (.szs = Yaz0 SARC, members named by hash): patches every BFLYT in place (the sizes never change, so the
    archive keeps its exact structure). None when nothing changed."""
    raw = yaz0_decode(data)
    if raw[:4] != b'SARC' or struct.unpack_from('<H', raw, 6)[0] != 0xFEFF:
        return None
    buf = bytearray(raw)
    changed = False
    for key, start, end in sarc_members(raw):
        member = raw[start:end]
        if only is not None and key not in only:
            continue
        if member[:4] == b'FLYT':
            new = patch_layout(key, member, s)
            if new != member:
                buf[start:end] = new
                changed = True
                stats.append(key)
    return yaz0_store(bytes(buf)) if changed else None


def main():
    cmn, ratio, out = sys.argv[1], sys.argv[2], sys.argv[3]
    aspect = float(ratio.split(':')[0]) / float(ratio.split(':')[1]) if ':' in ratio else float(ratio)
    s = (16 / 9) / aspect
    stats = []
    for root, _, files in os.walk(cmn):
        for f in files:
            src = os.path.join(root, f)
            rel = os.path.relpath(src, cmn)
            data = open(src, 'rb').read()
            dialog = s < 1 and rel == 'common.sarc'
            if s < 1 and rel not in WIDE_ARCHIVES and not dialog:
                continue  # only race and replay HUDs; menus, title and loading keep the game's 16:9 layouts
            if f.endswith('.sarc'):
                arc = Sarc(data)
                changed = False
                for name in arc.order:
                    if name.endswith('.szs'):
                        new = patch_szs(arc.files[name], s, stats, DIALOG_KEYS if dialog else None)
                        if new is not None:
                            arc.files[name] = new
                            changed = True
                result = arc.write() if changed else None
            elif f.endswith('.szs'):
                result = patch_szs(data, s, stats, DIALOG_KEYS if dialog else None)
            else:
                result = None
            if result is not None:
                dst = os.path.join(out, 'UI', 'cmn', rel)
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                open(dst, 'wb').write(result)
    print(f'squeeze {s:.4f}: {len(stats)} layouts patched')


if __name__ == '__main__':
    main()
