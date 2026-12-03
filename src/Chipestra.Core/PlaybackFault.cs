// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System.Runtime.InteropServices;

namespace Chipestra.Core
{
    /// <summary>
    /// What the playback thread knows about exceptions thrown while it renders (the native
    /// ChipestraPlaybackFault). <see cref="Faulted"/> means the thread has given up rendering.
    /// </summary>
    public readonly record struct PlaybackFault(bool Faulted, ulong ExceptionCount, uint ConsecutiveCount, string LastMessage);

    /// <summary>Mirrors the native ChipestraPlaybackFault C ABI struct (chipestra_abi.h) field for field.</summary>
    [StructLayout(LayoutKind.Sequential)]
    internal struct NativePlaybackFault
    {
        public byte Faulted;
        public uint ConsecutiveCount;
        public ulong ExceptionCount;

        [MarshalAs(UnmanagedType.ByValArray, SizeConst = 256)]
        public byte[] LastMessage;
    }
}
