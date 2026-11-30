// Made by tools/trunk/make_art.sh from art/trunk/out/layout.json (art/trunk/build_trunk.py): where the trunk picture's
// parts land in the window, in points. Do not edit by hand: change the scene and render again.
#pragma once
static const CGFloat kTrunkW = 1344, kTrunkH = 800;
struct TrunkSub { CGFloat cx, cy, rx, ry, outer; };
static const TrunkSub kTrunkSubs[2] = {{518.0, 181.4, 69.5, 69.8, 107.3}, {826.0, 181.4, 69.5, 69.8, 107.3}};
static const CGFloat kTrunkTitle[4] = {501.6, 321.6, 844.0, 382.6};   // x0 y0 x1 y1
static const CGFloat kTrunkAmp[4] = {494.0, 410.0, 1012.0, 570.0};
static const CGFloat kTrunkLid[4] = {364.4, 53.1, 979.6, 333.1};
static const CGFloat kTrunkCDs[5][4] = {{340.9, 465.6, 467.3, 482.6}, {342.1, 483.1, 468.0, 500.0}, {343.2, 500.5, 468.7, 517.3}, {344.3, 517.8, 469.4, 534.5}, {345.4, 535.0, 470.1, 551.6}};   // the labelled CDs' front edges, top first
static const CGFloat kTrunkPlate[4] = {580.6, 661.8, 763.4, 710.0};   // the licence plate
static const CGFloat kTrunkRingMid = 0.860;   // the iced rim's middle, as a share of its outer radius
static const CGFloat kTrunkConeCrop[4] = {406.0, 70.0, 938.0, 293.0};
static const int kTrunkConeFrames = 6;
