// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System;

namespace Chipestra.Core
{
    /// <summary>
    /// A struct that crosses the C ABI has a different size in chipestra_native.dll than in this Core.
    /// The native side writes into buffers this side allocates, so a mismatch would overrun them.
    /// Thrown at startup, before any native call that uses the structs.
    /// </summary>
    public sealed class NativeStructLayoutMismatchException : Exception
    {
        public NativeStructLayoutMismatchException(string structName, uint? nativeSize, uint managedSize)
            : base(nativeSize.HasValue
                ? $"The C ABI struct {structName} is {nativeSize.Value} bytes in chipestra_native.dll but {managedSize} bytes in this application. " +
                  "The application and chipestra_native.dll are from different builds - reinstall or rebuild so they match."
                : $"chipestra_native.dll lists fewer C ABI structs than this application uses (missing {structName}). " +
                  "The application and chipestra_native.dll are from different builds - reinstall or rebuild so they match.")
        {
            StructName = structName;
            NativeSize = nativeSize;
            ManagedSize = managedSize;
        }

        public string StructName { get; }

        /// <summary>The DLL's size for the struct, or null if the DLL's list is too short to include it.</summary>
        public uint? NativeSize { get; }

        public uint ManagedSize { get; }
    }
}
