// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System.Collections.Generic;
using System.Diagnostics;
using System.Text.RegularExpressions;

namespace Chipestra.App.ViewModels
{
    /// <summary>
    /// Reformats each active channel's raw Native DeviceName/ChannelName into the two-row
    /// Channel Strip display: a device-name row (the chip model, with a "-N" suffix only when
    /// that model appears more than once in the Machine) and a ch row ("category Nch", where the
    /// category word follows each chip manufacturer's naming convention and N restarts at 1 for
    /// every physical chip instance).
    ///
    /// Pure presentation-layer transformation. Instance numbers are parsed from markers in the
    /// raw strings (e.g. "YM1"/"YM2", "AY1".."AY5", "#1"/"#2") rather than from registration
    /// order, so reordering a Machine's channel registration cannot renumber the display.
    ///
    /// Input matching none of the known patterns falls back to the raw strings unchanged
    /// (multi-instance ambiguity is then resolved by first-encounter order) and fires
    /// <see cref="Debug.Assert"/> as a developer-only signal (compiled out of Release builds).
    /// </summary>
    internal static class ChannelDisplayNameFormatter
    {
        private static readonly Regex TrailingDigits = new(@"(\d+)\s*$", RegexOptions.Compiled);
        private static readonly Regex AyPattern = new(@"^AY(\d+)\s+(\d+)$", RegexOptions.Compiled);
        private static readonly Regex DariusYm2203Pattern = new(@"^YM(\d+)\s+(FM|PSG)(\d+)$", RegexOptions.Compiled);
        private static readonly Regex PlainFmSsgPattern = new(@"^(FM|SSG)\s*(\d+)$", RegexOptions.Compiled);
        private static readonly Regex NumberedMsm5205Pattern = new(@"^MSM5205-(\d+)$", RegexOptions.Compiled);
        private static readonly Regex Ym2610Pattern = new(@"^(ADPCM-A|ADPCM-B|FM|SSG)\s*(\d*)$", RegexOptions.Compiled);
        private static readonly Regex Rp2a03PulsePattern = new(@"^Pulse\s*(\d+)$", RegexOptions.Compiled);
        private static readonly Regex OkiInstancePattern = new(@"#(\d+)", RegexOptions.Compiled);

        /// <summary>One parsed entry: the real chip model, its instance token within
        /// this Machine (null if the model is known to never need numbering, e.g. it
        /// always has exactly one instance on every board that uses it), the ch-row
        /// category word, and the ch-row channel number.</summary>
        private readonly struct Parsed
        {
            public Parsed(string model, string? instanceToken, string category, int channelNumber)
            {
                Model = model;
                InstanceToken = instanceToken;
                Category = category;
                ChannelNumber = channelNumber;
            }

            public string Model { get; }
            public string? InstanceToken { get; }
            public string Category { get; }
            public int ChannelNumber { get; }
        }

        /// <summary>
        /// Formats every entry in <paramref name="raw"/> (in order) into (deviceDisplay,
        /// channelDisplay) pairs, e.g. ("YM2203-1", "FM 1ch"). Call once per Rebind()
        /// with every ACTIVE channel's raw strings - the per-model instance count (and
        /// therefore whether "-N" is shown at all) depends on every channel in the
        /// Machine, not just one.
        /// </summary>
        public static IReadOnlyList<(string DeviceDisplay, string ChannelDisplay)> Format(
            IReadOnlyList<(string DeviceName, string ChannelName)> raw)
        {
            var parsed = new Parsed[raw.Count];
            var fallbackInstanceByRawDeviceName = new Dictionary<string, string>();
            for (int i = 0; i < raw.Count; i++)
            {
                parsed[i] = ParseOne(raw[i].DeviceName, raw[i].ChannelName, fallbackInstanceByRawDeviceName);
            }

        // Distinct instance tokens seen per model; only their count decides whether "-N" is shown.
        // The number shown is always the parsed token itself, never a re-indexed position.
            var distinctInstancesByModel = new Dictionary<string, HashSet<string>>();
            foreach (Parsed p in parsed)
            {
                if (p.InstanceToken == null)
                {
                    continue;
                }
                if (!distinctInstancesByModel.TryGetValue(p.Model, out HashSet<string>? set))
                {
                    set = new HashSet<string>();
                    distinctInstancesByModel[p.Model] = set;
                }
                set.Add(p.InstanceToken);
            }

            var result = new (string, string)[raw.Count];
            for (int i = 0; i < raw.Count; i++)
            {
                Parsed p = parsed[i];
                bool needsSuffix = p.InstanceToken != null
                    && distinctInstancesByModel.TryGetValue(p.Model, out HashSet<string>? set)
                    && set.Count > 1;
                string deviceDisplay = needsSuffix ? $"{p.Model}-{p.InstanceToken}" : p.Model;
                string channelDisplay = $"{p.Category} {p.ChannelNumber}ch";
                result[i] = (deviceDisplay, channelDisplay);
            }
            return result;
        }

        /// <summary>
        /// True when <paramref name="deviceName"/> / <paramref name="channelName"/> (as a Machine names its channels)
        /// match a rule of this class. A name without a rule is shown as it is and trips a Debug assertion.
        /// </summary>
        internal static bool IsRecognized(string deviceName, string channelName) => ParseKnown(deviceName, channelName) != null;

        private static Parsed ParseOne(string deviceName, string channelName,
                                        Dictionary<string, string> fallbackInstanceByRawDeviceName)
        {
            Parsed? known = ParseKnown(deviceName, channelName);
            if (known != null)
            {
                return known.Value;
            }

            // Fallback for an unrecognized pattern: never crash; Debug.Assert flags it for developers.
            Debug.Assert(false,
                $"ChannelDisplayNameFormatter: unrecognized DeviceName '{deviceName}' / ChannelName '{channelName}' " +
                "- falling back to raw strings with registration-order instance numbering. " +
                "Add a dedicated parsing rule for this chip's naming convention.");

            if (!fallbackInstanceByRawDeviceName.TryGetValue(deviceName, out string? fallbackInstance))
            {
                fallbackInstance = (fallbackInstanceByRawDeviceName.Count + 1).ToString();
                fallbackInstanceByRawDeviceName[deviceName] = fallbackInstance;
            }
            Parsed raw = NamedByCategory(deviceName, channelName);
            return new Parsed(deviceName, fallbackInstance, raw.Category, raw.ChannelNumber);
        }

        // A chip whose channels are named "<category> <number>", "<category><number>" or just "<category>" (the
        // number is 1 then): the category is the name without its trailing number.
        private static Parsed NamedByCategory(string deviceName, string channelName)
        {
            Match trailing = TrailingDigits.Match(channelName);
            int number = trailing.Success ? int.Parse(trailing.Groups[1].Value) : 1;
            string category = trailing.Success ? channelName[..trailing.Index].TrimEnd() : channelName;
            if (category.Length == 0)
            {
                category = channelName;
            }
            return new Parsed(deviceName, null, category, number);
        }

        private static Parsed? ParseKnown(string deviceName, string channelName)
        {
            Match m;

            switch (deviceName)
            {
                case "DAC1":
                    return new Parsed("YM3012", "1", "DAC", 1);
                case "DAC2":
                    return new Parsed("YM3012", "2", "DAC", 1);
                case "63701X":
                    return new Parsed("63701X", null, "PCM", TrailingDigitOrOne(channelName));
                case "C140":
                    return new Parsed("C140", null, "PCM", TrailingDigitOrOne(channelName));
                case "C219":
                    return new Parsed("C219", null, "PCM", TrailingDigitOrOne(channelName));
                case "C352":
                    return new Parsed("C352", null, "PCM", TrailingDigitOrOne(channelName));
                case "CUS30":
                    return new Parsed("CUS30", null, "WSG", TrailingDigitOrOne(channelName));
                case "15XX":
                    return new Parsed("15XX", null, "WSG", TrailingDigitOrOne(channelName));
                case "WSG (TTL)":
                    return new Parsed("WSG (TTL)", null, "WSG", TrailingDigitOrOne(channelName));
                case "54XX":
                    return new Parsed("54XX", null, "Noise", TrailingDigitOrOne(channelName));
                case "52XX":
                    return new Parsed("52XX", null, "Voice", 1);
                case "Engine":
                    return new Parsed("Engine", null, "Engine", 1);
                case "VLM5030":
                    return new Parsed("VLM5030", null, "VLM", 1);
                case "K005289":
                    return new Parsed("K005289", null, "SCC", TrailingDigitOrOne(channelName));
                case "MSM5205":
                    return new Parsed("MSM5205", null, "ADPCM", 1);
                case "RP2A03":
                    m = Rp2a03PulsePattern.Match(channelName);
                    return m.Success
                        ? new Parsed("RP2A03", null, "Pulse", int.Parse(m.Groups[1].Value))
                        : new Parsed("RP2A03", null, channelName, 1);
                case "DAC (R-2R)":
                    return new Parsed("DAC (R-2R)", null, "DAC", 1);
                case "i8039":
                    return new Parsed("i8039", null, "DAC", 1);
                case "315-5818":
                    return new Parsed("315-5818", null, "PWM " + channelName, 1);
                case "DSB1":
                case "DSB2":
                    return new Parsed(deviceName, null, "MPEG " + channelName, 1);
                case "315-5218":
                    return new Parsed("315-5218", null, "PCM", TrailingDigitOrOne(channelName));
                case "315-5218 Rear":
                    return new Parsed("315-5218 Rear", null, "PCM", TrailingDigitOrOne(channelName));
                case "SegaPCM (TTL)":
                    return new Parsed("SegaPCM (TTL)", null, "PCM", TrailingDigitOrOne(channelName));
                case "YM2612":
                case "YM3438":
                case "SN76489":
                case "VRC6":
                case "VRC7":
                case "N163":
                case "5B":
                case "RP2C33":
                case "YMF292-F":
                    return NamedByCategory(deviceName, channelName);
                case "YM2610":
                    m = Ym2610Pattern.Match(channelName);
                    if (m.Success)
                    {
                        string category = m.Groups[1].Value;
                        int ch = m.Groups[2].Success && m.Groups[2].Value.Length > 0
                            ? int.Parse(m.Groups[2].Value)
                            : 1;
                        return new Parsed("YM2610", null, category, ch);
                    }
                    break;
                case "YM2151":
                    return new Parsed("YM2151", null, "FM", TrailingDigitOrOne(channelName));
                case "AY8910":
                    m = AyPattern.Match(channelName);
                    if (m.Success)
                    {
                        return new Parsed("AY8910", m.Groups[1].Value, "PSG", int.Parse(m.Groups[2].Value));
                    }
                    break;
                case "YM2203":
                    m = DariusYm2203Pattern.Match(channelName);
                    if (m.Success)
                    {
                        string category = m.Groups[2].Value == "PSG" ? "SSG" : "FM";
                        return new Parsed("YM2203", m.Groups[1].Value, category, int.Parse(m.Groups[3].Value));
                    }
                    m = PlainFmSsgPattern.Match(channelName);
                    if (m.Success)
                    {
                        return new Parsed("YM2203", null, m.Groups[1].Value, int.Parse(m.Groups[2].Value));
                    }
                    break;
                default:
                    if (deviceName.StartsWith("YMW258-F", System.StringComparison.Ordinal))
                    {
                        Match chip = OkiInstancePattern.Match(deviceName);
                        if (chip.Success)
                        {
                            return new Parsed("YMW258-F", chip.Groups[1].Value, "PCM", TrailingDigitOrOne(channelName));
                        }
                    }
                    if (deviceName.StartsWith("YMF292-F", System.StringComparison.Ordinal))
                    {
                        Match chip = OkiInstancePattern.Match(deviceName);
                        if (chip.Success)
                        {
                            Parsed named = NamedByCategory("YMF292-F", channelName);
                            return new Parsed("YMF292-F", chip.Groups[1].Value, named.Category, named.ChannelNumber);
                        }
                    }
                    Match msm = NumberedMsm5205Pattern.Match(deviceName);
                    if (msm.Success)
                    {
                        return new Parsed("MSM5205", msm.Groups[1].Value, "ADPCM", TrailingDigitOrOne(channelName));
                    }
                    if (deviceName.StartsWith("OKIM6295", System.StringComparison.Ordinal))
                    {
                        Match inst = OkiInstancePattern.Match(deviceName);
                        if (inst.Success)
                        {
                            return new Parsed("OKIM6295", inst.Groups[1].Value, "ADPCM", TrailingDigitOrOne(channelName));
                        }
                        if (deviceName == "OKIM6295")
                        {
                            return new Parsed("OKIM6295", null, "ADPCM", TrailingDigitOrOne(channelName));
                        }
                    }
                    break;
            }

            return null;
        }

        private static int TrailingDigitOrOne(string channelName)
        {
            Match m = TrailingDigits.Match(channelName);
            return m.Success ? int.Parse(m.Groups[1].Value) : 1;
        }
    }
}
