// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using Chipestra.Core;

namespace Chipestra.App.ViewModels
{
    /// <summary>How a track is named on screen: its XML id and its title, "ID | TITLE".</summary>
    public static class TrackLabel
    {
        public static string Format(TrackDefinition track) => $"{track.Id} | {track.DisplayName}";
    }
}
