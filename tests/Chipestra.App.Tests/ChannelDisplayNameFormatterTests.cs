// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System.Collections.Generic;
using Chipestra.App.ViewModels;
using Xunit;

namespace Chipestra.App.Tests
{
    public class ChannelDisplayNameFormatterTests
    {
        [Fact]
        public void Format_Rp2a03Channels_ShowTheChipOnceWithPulseNumbers()
        {
            var raw = new List<(string, string)>
            {
                ("RP2A03", "Pulse 1"),
                ("RP2A03", "Pulse 2"),
                ("RP2A03", "Triangle"),
                ("RP2A03", "Noise"),
                ("RP2A03", "DMC"),
            };

            var shown = ChannelDisplayNameFormatter.Format(raw);

            Assert.Equal(5, shown.Count);
            Assert.All(shown, s => Assert.Equal("RP2A03", s.DeviceDisplay));
            Assert.Equal("Pulse 1ch", shown[0].ChannelDisplay);
            Assert.Equal("Pulse 2ch", shown[1].ChannelDisplay);
            Assert.Equal("Triangle 1ch", shown[2].ChannelDisplay);
            Assert.Equal("Noise 1ch", shown[3].ChannelDisplay);
            Assert.Equal("DMC 1ch", shown[4].ChannelDisplay);
        }

        [Fact]
        public void Format_SegaPcmChip_ShowsItsNumber()
        {
            var shown = ChannelDisplayNameFormatter.Format(new List<(string, string)> { ("315-5218", "PCM 1"), ("315-5218", "PCM 16") });

            Assert.All(shown, s => Assert.Equal("315-5218", s.DeviceDisplay));
            Assert.Equal("PCM 1ch", shown[0].ChannelDisplay);
            Assert.Equal("PCM 16ch", shown[1].ChannelDisplay);
        }

        [Fact]
        public void Format_DiscreteSegaPcm_ShowsItsDescriptiveName()
        {
            var shown = ChannelDisplayNameFormatter.Format(new List<(string, string)>
            {
                ("SegaPCM (TTL)", "PCM 1"), ("SegaPCM (TTL)", "PCM 8"),
            });

            Assert.All(shown, s => Assert.Equal("SegaPCM (TTL)", s.DeviceDisplay));
            Assert.Equal("PCM 1ch", shown[0].ChannelDisplay);
            Assert.Equal("PCM 8ch", shown[1].ChannelDisplay);
        }

        [Fact]
        public void Format_Super32xPwmUnit_ShowsTheNumberOfTheChipThatHoldsIt()
        {
            var shown = ChannelDisplayNameFormatter.Format(new List<(string, string)> { ("315-5818", "Left"), ("315-5818", "Right") });

            Assert.All(shown, s => Assert.Equal("315-5818", s.DeviceDisplay));
            Assert.Equal("PWM Left 1ch", shown[0].ChannelDisplay);
            Assert.Equal("PWM Right 1ch", shown[1].ChannelDisplay);
        }

        // Every device / channel name pair the Machines register (read from the Machine sources). A pair without a
        // rule would be shown as it is, with a Debug assertion; this list is the first place to add a new one.
        public static IEnumerable<object[]> AllMachineChannelNames()
        {
            var pairs = new List<(string Device, string Channel)>();
            void Add(string device, params string[] channels)
            {
                foreach (string c in channels) pairs.Add((device, c));
            }

            Add("YM2151", "FM1", "FM8", "FM 1", "FM 8");
            Add("MSM5205-1", "ADPCM"); Add("MSM5205-2", "ADPCM"); Add("MSM5205", "ADPCM");
            Add("YM2203", "FM1", "FM3", "SSG1", "SSG3", "FM 1", "FM 3", "SSG 1", "SSG 3", "YM1 FM1", "YM1 PSG3", "YM2 FM2", "YM2 PSG1");
            Add("OKIM6295", "Voice1", "Voice4"); Add("OKIM6295 #1", "Voice1", "Voice4"); Add("OKIM6295 #2", "Voice1", "Voice4");
            Add("AY8910", "AY1 1", "AY1 3", "AY2 1", "AY2 3", "AY5 3");
            Add("K005289", "K005289 1", "K005289 2"); Add("VLM5030", "VLM5030");
            Add("i8039", "DAC"); Add("63701X", "Voice1", "Voice2"); Add("DAC (R-2R)", "Output"); Add("C140", "Voice1", "Voice24"); Add("C219", "Voice1", "Voice16"); Add("C352", "Voice1", "Voice32"); Add("CUS30", "Voice1", "Voice8"); Add("15XX", "Voice1", "Voice8"); Add("WSG (TTL)", "Voice1", "Voice3"); Add("54XX", "Noise1", "Noise3"); Add("52XX", "Voice"); Add("Engine", "Engine"); Add("DAC1", "Output"); Add("DAC2", "Output");
            Add("RP2A03", "Pulse 1", "Pulse 2", "Triangle", "Noise", "DMC");
            Add("RP2C33", "Wave");
            Add("VRC6", "Pulse 1", "Pulse 2", "Saw"); Add("VRC7", "FM1", "FM6"); Add("N163", "Wave 1", "Wave 8"); Add("5B", "Tone 1", "Tone 3");
            Add("YM2612", "FM 1", "FM 6", "DAC"); Add("SN76489", "Tone 1", "Tone 3", "Noise");
            Add("315-5818", "Left", "Right");
            Add("YMW258-F #1", "PCM 1", "PCM 28"); Add("YMW258-F #2", "PCM 1", "PCM 28");
            Add("YM3438", "FM1", "FM6", "DAC");
            Add("315-5218", "PCM 1", "PCM 16"); Add("315-5218 Rear", "PCM 1", "PCM 16");
            Add("SegaPCM (TTL)", "PCM 1", "PCM 8");
            Add("YMF292-F", "PCM 1", "PCM 32", "DSP Left", "DSP Right");
            Add("YMF292-F #1", "PCM 1", "PCM 32", "DSP Left", "DSP Right"); Add("YMF292-F #2", "PCM 1", "PCM 32", "DSP Left", "DSP Right");
            Add("DSB1", "Left", "Right"); Add("DSB2", "Left", "Right");
            Add("YM2610", "FM 1", "SSG 1", "ADPCM-A 1", "ADPCM-A 6", "ADPCM-B");
            foreach ((string device, string channel) in pairs)
            {
                yield return new object[] { device, channel };
            }
        }

        [Theory]
        [MemberData(nameof(AllMachineChannelNames))]
        public void EveryNameOfEveryMachine_HasARule(string device, string channel)
        {
            Assert.True(ChannelDisplayNameFormatter.IsRecognized(device, channel), $"no rule for '{device}' / '{channel}'");
        }

        [Fact]
        public void AnUnknownName_HasNoRule()
        {
            Assert.False(ChannelDisplayNameFormatter.IsRecognized("NOT_A_CHIP", "Voice 1"));
        }

        // The names that had no rule before were shown by the fallback: the device name as it is, and the channel name
        // without its trailing number plus the number. The rules added for them must show exactly the same.
        [Theory]
        [InlineData("YM2612", "FM 1", "YM2612", "FM 1ch")]
        [InlineData("YM2612", "DAC", "YM2612", "DAC 1ch")]
        [InlineData("SN76489", "Tone 3", "SN76489", "Tone 3ch")]
        [InlineData("SN76489", "Noise", "SN76489", "Noise 1ch")]
        [InlineData("YM3438", "FM2", "YM3438", "FM 2ch")]
        [InlineData("YM3438", "DAC", "YM3438", "DAC 1ch")]
        [InlineData("VRC6", "Pulse 2", "VRC6", "Pulse 2ch")]
        [InlineData("VRC6", "Saw", "VRC6", "Saw 1ch")]
        [InlineData("VRC7", "FM6", "VRC7", "FM 6ch")]
        [InlineData("N163", "Wave 5", "N163", "Wave 5ch")]
        [InlineData("5B", "Tone 2", "5B", "Tone 2ch")]
        [InlineData("RP2C33", "Wave", "RP2C33", "Wave 1ch")]
        [InlineData("YMF292-F", "PCM 17", "YMF292-F", "PCM 17ch")]
        [InlineData("YMF292-F", "DSP Left", "YMF292-F", "DSP Left 1ch")]
        [InlineData("YMF292-F", "DSP Right", "YMF292-F", "DSP Right 1ch")]
        [InlineData("YM2203", "FM 2", "YM2203", "FM 2ch")]
        [InlineData("YM2203", "SSG 3", "YM2203", "SSG 3ch")]
        public void NamesThatHadNoRule_ShowTheSameAsBefore(string device, string channel, string expectedDevice, string expectedChannel)
        {
            var shown = ChannelDisplayNameFormatter.Format(new List<(string, string)> { (device, channel) });

            Assert.Equal(expectedDevice, shown[0].DeviceDisplay);
            Assert.Equal(expectedChannel, shown[0].ChannelDisplay);
        }

        [Fact]
        public void TwoNumberedMsm5205_AreShownWithTheirNumbers_AsBefore()
        {
            var shown = ChannelDisplayNameFormatter.Format(new List<(string, string)> { ("MSM5205-1", "ADPCM"), ("MSM5205-2", "ADPCM") });

            Assert.Equal("MSM5205-1", shown[0].DeviceDisplay);
            Assert.Equal("MSM5205-2", shown[1].DeviceDisplay);
            Assert.Equal("ADPCM 1ch", shown[0].ChannelDisplay);
            Assert.Equal("ADPCM 1ch", shown[1].ChannelDisplay);
        }

        [Fact]
        public void Format_TwoScspsAndTheMpegDecoder_AreNumberedAndNamedByKind()
        {
            var shown = ChannelDisplayNameFormatter.Format(new List<(string, string)>
            {
                ("YMF292-F #1", "PCM 1"), ("YMF292-F #2", "PCM 32"), ("YMF292-F #1", "DSP Left"), ("YMF292-F #1", "DSP Right"), ("DSB2", "Left"), ("DSB2", "Right"),
            });

            Assert.Equal("YMF292-F-1", shown[0].DeviceDisplay);
            Assert.Equal("YMF292-F-2", shown[1].DeviceDisplay);
            Assert.Equal("PCM 32ch", shown[1].ChannelDisplay);
            Assert.Equal("DSP Left 1ch", shown[2].ChannelDisplay);
            Assert.Equal("DSP Right 1ch", shown[3].ChannelDisplay);
            Assert.Equal("MPEG Left 1ch", shown[4].ChannelDisplay);
            Assert.Equal("MPEG Right 1ch", shown[5].ChannelDisplay);
        }

        [Fact]
        public void Format_TwoMultiPcmChips_AreNumberedLikeOtherRepeatedChips()
        {
            var shown = ChannelDisplayNameFormatter.Format(new List<(string, string)>
            {
                ("YMW258-F #1", "PCM 1"), ("YMW258-F #1", "PCM 28"), ("YMW258-F #2", "PCM 1"),
            });

            Assert.Equal("YMW258-F-1", shown[0].DeviceDisplay);
            Assert.Equal("YMW258-F-1", shown[1].DeviceDisplay);
            Assert.Equal("YMW258-F-2", shown[2].DeviceDisplay);
            Assert.Equal("PCM 1ch", shown[0].ChannelDisplay);
            Assert.Equal("PCM 28ch", shown[1].ChannelDisplay);
            Assert.Equal("PCM 1ch", shown[2].ChannelDisplay);
        }
    }
}
