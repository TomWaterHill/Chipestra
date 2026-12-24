// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
namespace Chipestra.Core
{
    /// <summary>
    /// Public entry point to the Native Core. UI and other managed code must
    /// call through here rather than through <see cref="NativeMethods"/> directly.
    /// </summary>
    public static class ChipestraRuntime
    {
        /// <summary>The C ABI version this Core is built against (chipestra_abi.h / chipestra_api.cpp kApiVersion).</summary>
        public const uint ExpectedApiVersion = 7;

        public static uint GetApiVersion() => NativeMethods.chipestra_get_api_version();

        /// <summary>
        /// Name and managed size of every struct the native side writes into, in the order of
        /// kAbiStructSizes in chipestra_api.cpp (chipestra_get_abi_struct_sizes).
        /// </summary>
        internal static (string Name, uint Size)[] ManagedStructSizes() => new (string, uint)[]
        {
            (nameof(ChipestraResolvedResourceNative), Size<ChipestraResolvedResourceNative>()),
            (nameof(AudioOutputFormat), Size<AudioOutputFormat>()),
            (nameof(AudioOutputDiagnostics), Size<AudioOutputDiagnostics>()),
            (nameof(NativePlaybackFault), Size<NativePlaybackFault>()),
            (nameof(ChipestraLogicalChannelInfo), Size<ChipestraLogicalChannelInfo>()),
            (nameof(ChipestraMasterState), Size<ChipestraMasterState>()),
            (nameof(MachineInfo), Size<MachineInfo>()),
            (nameof(ChipestraGameInfo), Size<ChipestraGameInfo>()),
            (nameof(ChipestraRequiredResourceInfo), Size<ChipestraRequiredResourceInfo>()),
            (nameof(ChipestraTrackInfo), Size<ChipestraTrackInfo>()),
            (nameof(ChipestraResolutionSummary), Size<ChipestraResolutionSummary>()),
            (nameof(ChipestraResolutionFailure), Size<ChipestraResolutionFailure>()),
            (nameof(ChipestraResolvedSource), Size<ChipestraResolvedSource>()),
        };

        private static uint Size<T>() where T : struct => (uint)System.Runtime.InteropServices.Marshal.SizeOf<T>();

        /// <summary>
        /// Compares the native struct sizes with <see cref="ManagedStructSizes"/> and throws
        /// <see cref="NativeStructLayoutMismatchException"/> for the first struct that differs.
        /// </summary>
        internal static void CheckStructSizes(uint[] nativeSizes, (string Name, uint Size)[] managed)
        {
            for (int i = 0; i < managed.Length; i++)
            {
                uint? native = i < nativeSizes.Length ? nativeSizes[i] : (uint?)null;
                if (native != managed[i].Size)
                {
                    throw new NativeStructLayoutMismatchException(managed[i].Name, native, managed[i].Size);
                }
            }
        }

        /// <summary>
        /// Throws <see cref="NativeVersionMismatchException"/> unless the loaded chipestra_native.dll
        /// reports exactly <see cref="ExpectedApiVersion"/>, then <see cref="NativeStructLayoutMismatchException"/>
        /// if a struct that crosses the C ABI has a different size there. Called from the
        /// NativeRuntimeSession constructor, i.e. before any other native call.
        /// </summary>
        public static void EnsureCompatibleNativeVersion()
        {
            uint actual;
            try
            {
                actual = NativeMethods.chipestra_get_api_version();
            }
            catch (System.EntryPointNotFoundException)
            {
                throw new NativeVersionMismatchException(ExpectedApiVersion, null);
            }

            if (actual != ExpectedApiVersion)
            {
                throw new NativeVersionMismatchException(ExpectedApiVersion, actual);
            }

            uint count = NativeMethods.chipestra_get_abi_struct_sizes(new uint[0], 0);
            var nativeSizes = new uint[count];
            NativeMethods.chipestra_get_abi_struct_sizes(nativeSizes, count);
            CheckStructSizes(nativeSizes, ManagedStructSizes());
        }
    }
}
