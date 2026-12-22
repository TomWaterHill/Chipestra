// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using Chipestra.Core;
using Xunit;

namespace Chipestra.Core.Tests
{
    public class ChipestraRuntimeTests
    {
        [Fact]
        public void GetApiVersion_ReturnsExpectedVersion()
        {
            // Must match kApiVersion in chipestra_abi.h; bump both on a breaking ABI change.
            uint expected = 6u;
            uint actual = ChipestraRuntime.GetApiVersion();
            Assert.Equal(expected, actual);
            Assert.Equal(ChipestraRuntime.ExpectedApiVersion, expected);
        }

        [Fact]
        public void EnsureCompatibleNativeVersion_DoesNotThrow_WhenDllMatches()
        {
            ChipestraRuntime.EnsureCompatibleNativeVersion();
        }

        [Fact]
        public void NativeVersionMismatchException_MessageNamesBothVersions()
        {
            var mismatch = new NativeVersionMismatchException(3, 2);
            Assert.Contains("version 2", mismatch.Message);
            Assert.Contains("version 3", mismatch.Message);
            Assert.Equal(3u, mismatch.Expected);
            Assert.Equal(2u, mismatch.Actual);

            var missing = new NativeVersionMismatchException(3, null);
            Assert.Null(missing.Actual);
            Assert.Contains("does not report", missing.Message);
        }

        [Fact]
        public void NativeStructSizes_MatchTheManagedStructs()
        {
            var managed = ChipestraRuntime.ManagedStructSizes();
            uint count = NativeMethods.chipestra_get_abi_struct_sizes(new uint[0], 0);
            Assert.Equal((uint)managed.Length, count);
            var native = new uint[count];
            NativeMethods.chipestra_get_abi_struct_sizes(native, count);
            for (int i = 0; i < managed.Length; i++)
            {
                Assert.True(managed[i].Size == native[i], $"{managed[i].Name}: native {native[i]}, managed {managed[i].Size}");
            }
        }

        [Fact]
        public void CheckStructSizes_ReportsTheFirstStructThatDiffers()
        {
            var managed = ChipestraRuntime.ManagedStructSizes();
            var native = new uint[managed.Length];
            for (int i = 0; i < managed.Length; i++) native[i] = managed[i].Size;
            ChipestraRuntime.CheckStructSizes(native, managed);

            native[9] += 7;
            var different = Assert.Throws<NativeStructLayoutMismatchException>(() => ChipestraRuntime.CheckStructSizes(native, managed));
            Assert.Equal("ChipestraTrackInfo", different.StructName);
            Assert.Equal(managed[9].Size + 7, different.NativeSize);
            Assert.Equal(managed[9].Size, different.ManagedSize);

            var shortList = new uint[3];
            for (int i = 0; i < 3; i++) shortList[i] = managed[i].Size;
            var missing = Assert.Throws<NativeStructLayoutMismatchException>(() => ChipestraRuntime.CheckStructSizes(shortList, managed));
            Assert.Null(missing.NativeSize);
            Assert.Equal(managed[3].Name, missing.StructName);
        }

        [Fact]
        public void SelectWasapiSharedOutput_UnsupportedRate_ReturnsInvalidArgument()
        {
            using var session = new NativeRuntimeSession();
            Assert.Equal(ChipestraResult.InvalidArgument, session.SelectWasapiSharedOutput(12345));
        }

        [Fact]
        public void GetAudioOutputFormat_WithNoOutputSelected_ReturnsInvalidState()
        {
            using var session = new NativeRuntimeSession();
            Assert.Equal(ChipestraResult.InvalidState, session.GetAudioOutputFormat(out _));
        }

        [Fact]
        public void AudioOutputFormat_Describe_FormatsRateDepthKindChannels()
        {
            var format = new AudioOutputFormat
            {
                EndpointRateHz = 48000,
                BitsPerSample = 32,
                Channels = 2,
                SampleFormat = SampleFormat.Float,
            };
            Assert.Equal("48000 Hz / 32bit float / 2ch", format.Describe());
        }
    }
}
