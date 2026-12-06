// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System;

namespace Chipestra.App
{
    // Pure helpers for scrolling the Channel Strip row sideways with the mouse wheel and the tilt wheel.
    public static class ChannelStripScrolling
    {
        // One wheel notch (a Delta of 120) moves three strips.
        public const double PixelsPerNotch = 3 * 27.0;

        public const int WmMouseHWheel = 0x020E;
        private const int WheelDelta = 120;

        // The horizontal offset after a wheel movement. A positive delta (wheel away from the user, or tilt
        // left) scrolls toward the first channel for the vertical wheel; for the tilt wheel a positive delta
        // scrolls toward the last channel, so the caller passes the sign it wants through
        // <paramref name="towardEnd"/>. The result stays within 0..extent-viewport.
        public static double NextOffset(double currentOffset, int delta, bool towardEnd, double extentWidth, double viewportWidth)
        {
            double step = delta / (double)WheelDelta * PixelsPerNotch;
            double target = towardEnd ? currentOffset + step : currentOffset - step;
            double max = Math.Max(0.0, extentWidth - viewportWidth);
            return Math.Clamp(target, 0.0, max);
        }

        // The signed wheel delta carried in the high word of a WM_MOUSEHWHEEL wParam.
        public static int TiltDeltaFromWParam(long wParam)
        {
            return (short)((wParam >> 16) & 0xFFFF);
        }
    }
}
