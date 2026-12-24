// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System;
using System.Collections.Generic;
using Chipestra.App.ViewModels;
using Chipestra.Core;
using Xunit;

namespace Chipestra.App.Tests
{
    public class TrackLabelTests
    {
        [Fact]
        public void Format_PutsTheIdBeforeTheTitle()
        {
            var track = new TrackDefinition { Id = "PWM_02", DisplayName = "Sega", Command = 2 };

            Assert.Equal("PWM_02 | Sega", TrackLabel.Format(track));
        }

        [Fact]
        public void TrackIdSample_IsTheLongestIdOfTheListedGame()
        {
            var game = new GameDefinition
            {
                GameId = "G1",
                Title = "Game",
                MachineId = "TEST_MACHINE",
                VariantId = "STANDARD",
                RequiredResources = Array.Empty<RomResource>(),
                Tracks = new List<TrackDefinition>
                {
                    new TrackDefinition { Id = "C1", DisplayName = "One", Command = 1 },
                    new TrackDefinition { Id = "PWM_02", DisplayName = "Two", Command = 2 },
                },
            };
            var library = new LibraryViewModel(new Dictionary<string, GameDefinition> { { "G1", game } }, new MachineCatalogLookup());
            LibraryTreeNode node = library.DisplayNodes[0].Children[0].Children[0].Children[0];

            library.SelectedNode = node;

            Assert.Equal("PWM_02", library.TrackIdSample);
        }
    }
}
