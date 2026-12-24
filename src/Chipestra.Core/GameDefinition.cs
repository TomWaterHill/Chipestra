// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System;
using System.Collections.Generic;

namespace Chipestra.Core
{
    /// <summary>
    /// One Game's full definition (&lt;game&gt;): identity, which
    /// Machine/Variant it targets, the resources it needs, and its tracks. Parsed
    /// from a game definition XML by <see cref="GameDefinitionXml"/>.
    /// </summary>
    public sealed class GameDefinition
    {
        public required string GameId { get; init; }

        public required string Title { get; init; }

        /// <summary>MachineId this game targets (looked up via <see cref="NativeRuntimeSession.GetMachineInfo"/>/MachineRegistry).</summary>
        public required string MachineId { get; init; }

        /// <summary>VariantId, one of that Machine's registered Variants.</summary>
        public required string VariantId { get; init; }

        /// <summary>&lt;game manufacturer="..."&gt;: informational for an arcade game; for a console game it is the
        /// publisher, the level between the system and the game in the Library tree. Null if omitted.</summary>
        public string? Manufacturer { get; init; }

        /// <summary>&lt;game archive="..."&gt;: optional ROM-resolution archive
        /// scope hint (a ZIP stem or ROM Root subfolder name), or null if omitted.</summary>
        public string? Archive { get; init; }

        /// <summary>
        /// &lt;game level_gain_db="..."&gt;: the correction in dB that brings the loudness of the game's songs to the common
        /// target. It is applied only while level matching is switched on (<see cref="Player.SetLevelMatching"/>). 0 when omitted.
        /// </summary>
        public float LevelGainDb { get; init; }

        /// <summary>&lt;game dc_block="true"&gt;: a constant offset in the sound of the game's board is removed.</summary>
        public bool DcBlock { get; init; }

        /// <summary>&lt;game trim_lead="true"&gt;: the silence before a song's first sound is dropped.</summary>
        public bool TrimLead { get; init; }

        /// <summary>
        /// The text of the game's <c>&lt;driver&gt;</c> element (the settings of a game whose sound driver is called
        /// as routines of the game program, e.g. a console cartridge), or null if the XML has none. It is handed to
        /// the Machine as an extra resource named <c>driver_xml</c>; Native never interprets it.
        /// </summary>
        public string? DriverXml { get; init; }

        /// <summary>
        /// The <c>region</c> attribute of the <c>&lt;driver&gt;</c> element (<c>japan</c>, <c>usa</c> or <c>europe</c>),
        /// or null if there is none. Only a Mega Drive game uses it.
        /// </summary>
        public string? Region { get; init; }

        /// <summary>
        /// The name of the console the game is shown under: the Machine's display name, except that a Mega Drive game
        /// with a <see cref="Region"/> is shown as "Mega Drive (Japan)", "Genesis (North America)" or "Mega Drive (Europe)"; a Super 32X game as
        /// "Super 32X (Japan)", "Genesis 32X (North America)" or "Mega Drive 32X (Europe)".
        /// </summary>
        public string SystemName(string machineDisplayName)
        {
            if (!machineDisplayName.StartsWith("Mega Drive", StringComparison.Ordinal)) return machineDisplayName;
            // A Super 32X cartridge (its own variant, or a 68000 sound driver that reads the cartridge through the 32X window)
            if (VariantId.StartsWith("MEGADRIVE_32X", StringComparison.Ordinal) ||
                (DriverXml != null && DriverXml.Contains("cart_window=\"32x\"", StringComparison.Ordinal)))
            {
                return Region switch
                {
                    "usa" => "Genesis 32X (North America)",
                    "europe" => "Mega Drive 32X (Europe)",
                    _ => "Super 32X (Japan)",
                };
            }
            return Region switch
            {
                "usa" => "Genesis (North America)",
                "europe" => "Mega Drive (Europe)",
                _ => "Mega Drive (Japan)",
            };
        }

        public required IReadOnlyList<RomResource> RequiredResources { get; init; }

        public required IReadOnlyList<TrackDefinition> Tracks { get; init; }
    }
}
