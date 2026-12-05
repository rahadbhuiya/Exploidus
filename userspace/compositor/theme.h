/*
 * theme.h -- single source of truth for Exploidus GUI colours.
 *
 * Everything that draws UI (compositor, exui, gui_widgets, terminal,
 * exfiles, exeditor) should take its colours from here so the desktop
 * has one look instead of three palettes.
 *
 * Rules:
 *   - TH_ACCENT (cyan) is the only brand colour.
 *   - TH_OK / TH_WARN / TH_ERR are for REAL status only. Never draw a
 *     green "ok" for something that was not actually checked; use
 *     TH_UNKNOWN for "not checked yet".
 *
 * Values are 0x00RRGGBB (what the compositor's fb_* syscalls take).
 * Use TH_ARGB() for the 0xFFRRGGBB form that pixel-buffer apps use.
 */
#pragma once

#define TH_ARGB(c)     (0xFF000000u | (c))

/* surfaces */
#define TH_BG          0x0A0F14   /* desktop                      */
#define TH_SURFACE     0x0F1720   /* window body, lists           */
#define TH_ELEVATED    0x162030   /* title bars, toolbars, panels */
#define TH_HOVER       0x172A38   /* hovered / selected row       */
#define TH_BORDER      0x243445

/* text */
#define TH_TEXT        0xE6F1F7
#define TH_TEXT_2      0x93A7B8
#define TH_TEXT_3      0x7D91A3   /* >= 4.5:1 on TH_SURFACE       */

/* brand + status */
#define TH_ACCENT      0x22D3EE
#define TH_ON_ACCENT   0x06222A   /* text on an accent fill       */
#define TH_OK          0x34D399
#define TH_WARN        0xFBBF24
#define TH_ERR         0xF87171
#define TH_UNKNOWN     0x7D91A3   /* "not checked yet"            */
#define TH_ERR_BG      0x3A1D24   /* close-button hover fill      */

/* terminal */
#define TH_TERM_BG     0x0B1118

/* metrics (px) */
#define TH_TITLEBAR_H  32
#define TH_MENUBAR_H   28
#define TH_RADIUS      8
