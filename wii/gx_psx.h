// SPDX-License-Identifier: GPL-3.0-only
// The Wii's GX drawing the game's picture (wii/gx_psx.cpp)
#pragma once
#include "../machine/psx_scene.h"
// The EFB is the game's two frame buffers, one above the other: 640 x 480, two pixels to each of its 320 across
PsxScene *GxPsxInit(Psx &m);      // set as m.painter; nullptr: no memory
void GxPsxBegin();                // the state its drawing starts from: once, and after anything else has drawn
bool GxPsxMovie(const Psx &m);    // a picture of 24-bit colours (a movie) drawn where it is shown; false: there is none
void GxPsxDrawn();                // all is drawn
int GxPsxWide();                  // how many pixels across the frame buffers have been made: 256, 320 or 512
void GxPsxWhole();                // the left half of the video memory, 512 x 512, is the EFB, a pixel to a pixel (PsxScene::Whole); after GxPsxBegin
extern bool g_psxShort;           // the TV shows 240 lines: a picture of 480 (Castlevania's first logo) is drawn at half its height
