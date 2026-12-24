// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System;
using System.Collections.Generic;
using System.Linq;
using Chipestra.App.ViewModels;
using Chipestra.Core;
using Xunit;

namespace Chipestra.App.Tests
{
    // LibraryViewModel's tree-building logic, against
    // TEST_MACHINE (always registered, no ROM or real audio device needed).
    public class LibraryViewModelTests
    {
        private static GameDefinition MakeGame(string id, string title, string machineId = "TEST_MACHINE")
        {
            return new GameDefinition
            {
                GameId = id,
                Title = title,
                MachineId = machineId,
                VariantId = "STANDARD",
                RequiredResources = Array.Empty<RomResource>(),
                Tracks = new List<TrackDefinition>
                {
                    new TrackDefinition { Id = "T1", DisplayName = "Track 1", Command = 1 },
                },
            };
        }

        [Fact]
        public void DisplayNodes_NoSearch_ShowsFullCategoryManufacturerSystemGameHierarchy()
        {
            var catalog = new Dictionary<string, GameDefinition>(StringComparer.Ordinal)
            {
                { "G1", MakeGame("G1", "After Burner II") },
            };
            var library = new LibraryViewModel(catalog, new MachineCatalogLookup());

            LibraryTreeNode category = Assert.Single(library.DisplayNodes);
            Assert.False(category.IsGame);
            LibraryTreeNode manufacturer = Assert.Single(category.Children);
            Assert.False(manufacturer.IsGame);
            LibraryTreeNode system = Assert.Single(manufacturer.Children);
            Assert.False(system.IsGame);
            LibraryTreeNode game = Assert.Single(system.Children);
            Assert.True(game.IsGame);
            Assert.Equal("After Burner II", game.Header);
        }

        private static GameDefinition MakeTwoTrackGame(string id, string title)
        {
            return new GameDefinition
            {
                GameId = id,
                Title = title,
                MachineId = "TEST_MACHINE",
                VariantId = "STANDARD",
                RequiredResources = Array.Empty<RomResource>(),
                Tracks = new List<TrackDefinition>
                {
                    new TrackDefinition { Id = "T1", DisplayName = "Track 1", Command = 1 },
                    new TrackDefinition { Id = "T2", DisplayName = "Track 2", Command = 2 },
                },
            };
        }

        [Fact]
        public void SwitchingGames_PutsBackEachGamesTrackAndScrollPosition()
        {
            var catalog = new Dictionary<string, GameDefinition>(StringComparer.Ordinal)
            {
                { "G1", MakeTwoTrackGame("G1", "First") },
                { "G2", MakeTwoTrackGame("G2", "Second") },
            };
            var library = new LibraryViewModel(catalog, new MachineCatalogLookup());
            List<LibraryTreeNode> games = library.DisplayNodes[0].Children[0].Children[0].Children.ToList();
            var shownAt = new List<double>();
            var restored = new List<bool>();
            double position = 0;
            library.TrackListLeaving += id => library.RememberScrollOffset(id, position);
            library.TrackListShown += offset => shownAt.Add(offset);
            library.PropertyChanged += (_, e) =>
            {
                if (e.PropertyName == nameof(LibraryViewModel.SelectedTrack) && library.SelectedTrack != null)
                {
                    restored.Add(library.IsRestoringSelection);
                }
            };

            library.SelectedNode = games[0];
            library.SelectedTrack = library.Tracks[1];
            position = 7;
            library.SelectedNode = games[1];
            Assert.Null(library.SelectedTrack);          // a game shown the first time starts at the top, nothing selected
            position = 3;
            library.SelectedNode = games[0];

            Assert.Equal("T2", library.SelectedTrack?.Id);
            Assert.Equal(new double[] { 0, 0, 7 }, shownAt);
            Assert.Equal(new[] { false, true }, restored);   // the user's selection, then the one put back
        }

        private static GameDefinition MakeConsoleGame(string id, string title, string? publisher)
        {
            return new GameDefinition
            {
                GameId = id,
                Title = title,
                MachineId = "NINTENDO_NES",
                VariantId = "NES_BASE",
                Manufacturer = publisher,
                RequiredResources = Array.Empty<RomResource>(),
                Tracks = new List<TrackDefinition>
                {
                    new TrackDefinition { Id = "T1", DisplayName = "Track 1", Command = 1 },
                },
            };
        }

        [Fact]
        public void DisplayNodes_ConsoleGame_HasAPublisherLevelBetweenSystemAndGame()
        {
            var catalog = new Dictionary<string, GameDefinition>(StringComparer.Ordinal)
            {
                { "G1", MakeConsoleGame("G1", "Star Soldier", "Hudson") },
            };
            var library = new LibraryViewModel(catalog, new MachineCatalogLookup());

            LibraryTreeNode category = Assert.Single(library.DisplayNodes);
            Assert.Equal("CONSOLE", category.Header);
            LibraryTreeNode maker = Assert.Single(category.Children);
            Assert.Equal("Nintendo", maker.Header);
            LibraryTreeNode system = Assert.Single(maker.Children);
            Assert.Equal("NES", system.Header);
            LibraryTreeNode publisher = Assert.Single(system.Children);
            Assert.False(publisher.IsGame);
            Assert.Equal("Hudson", publisher.Header);
            LibraryTreeNode game = Assert.Single(publisher.Children);
            Assert.True(game.IsGame);
            Assert.Equal("Star Soldier", game.Header);
        }

        [Fact]
        public void DisplayNodes_ConsoleGames_AreGroupedByPublisherInAlphabeticalOrder()
        {
            var catalog = new Dictionary<string, GameDefinition>(StringComparer.Ordinal)
            {
                { "G1", MakeConsoleGame("G1", "Zeta Game", "Konami") },
                { "G2", MakeConsoleGame("G2", "Alpha Game", "Hudson") },
                { "G3", MakeConsoleGame("G3", "Beta Game", "Konami") },
            };
            var library = new LibraryViewModel(catalog, new MachineCatalogLookup());

            LibraryTreeNode system = library.DisplayNodes[0].Children[0].Children[0];
            Assert.Equal(new[] { "Hudson", "Konami" }, system.Children.Select(c => c.Header).ToArray());
            Assert.Equal(new[] { "Beta Game", "Zeta Game" }, system.Children[1].Children.Select(c => c.Header).ToArray());
        }

        [Theory]
        [InlineData(null)]
        [InlineData("")]
        [InlineData("   ")]
        public void DisplayNodes_ConsoleGameWithoutPublisher_IsListedUnderUnknown(string? publisher)
        {
            var catalog = new Dictionary<string, GameDefinition>(StringComparer.Ordinal)
            {
                { "G1", MakeConsoleGame("G1", "Some Game", publisher) },
            };
            var library = new LibraryViewModel(catalog, new MachineCatalogLookup());

            LibraryTreeNode system = library.DisplayNodes[0].Children[0].Children[0];
            LibraryTreeNode unknown = Assert.Single(system.Children);
            Assert.Equal("Unknown", unknown.Header);
            Assert.Equal("Some Game", Assert.Single(unknown.Children).Header);
        }

        [Fact]
        public void DisplayNodes_ArcadeGame_HasNoPublisherLevel()
        {
            GameDefinition arcade = MakeGame("G1", "After Burner II");
            arcade = new GameDefinition
            {
                GameId = arcade.GameId,
                Title = arcade.Title,
                MachineId = arcade.MachineId,
                VariantId = arcade.VariantId,
                Manufacturer = "Sega",
                RequiredResources = arcade.RequiredResources,
                Tracks = arcade.Tracks,
            };
            var catalog = new Dictionary<string, GameDefinition>(StringComparer.Ordinal) { { "G1", arcade } };
            var library = new LibraryViewModel(catalog, new MachineCatalogLookup());

            LibraryTreeNode system = library.DisplayNodes[0].Children[0].Children[0];
            Assert.True(Assert.Single(system.Children).IsGame);
        }

        [Fact]
        public void DisplayNodes_ArcadeGames_AreListedUnderTheGamesOwnMaker()
        {
            GameDefinition Arcade(string id, string title, string? maker)
            {
                GameDefinition game = MakeGame(id, title);
                return new GameDefinition
                {
                    GameId = game.GameId,
                    Title = game.Title,
                    MachineId = game.MachineId,
                    VariantId = game.VariantId,
                    Manufacturer = maker,
                    RequiredResources = game.RequiredResources,
                    Tracks = game.Tracks,
                };
            }
            var catalog = new Dictionary<string, GameDefinition>(StringComparer.Ordinal)
            {
                { "G1", Arcade("G1", "Board Maker's Game", null) },
                { "G2", Arcade("G2", "Another Maker's Game", "Another Maker") },
            };
            var library = new LibraryViewModel(catalog, new MachineCatalogLookup());

            LibraryTreeNode category = Assert.Single(library.DisplayNodes);
            Assert.Equal(2, category.Children.Count);
            LibraryTreeNode other = category.Children.Single(n => n.Header == "Another Maker");
            LibraryTreeNode board = category.Children.Single(n => n.Header != "Another Maker");
            Assert.Equal(board.Children.Single().Header, other.Children.Single().Header);   // the same system name
            Assert.Equal("Another Maker's Game", other.Children.Single().Children.Single().Header);
        }

        [Fact]
        public void SelectedNode_OnGameNode_PopulatesSelectedGameAndTracks()
        {
            GameDefinition game = MakeGame("G1", "After Burner II");
            var catalog = new Dictionary<string, GameDefinition>(StringComparer.Ordinal) { { "G1", game } };
            var library = new LibraryViewModel(catalog, new MachineCatalogLookup());

            LibraryTreeNode gameNode = library.DisplayNodes[0].Children[0].Children[0].Children[0];
            library.SelectedNode = gameNode;

            Assert.Same(game, library.SelectedGame);
            Assert.Single(library.Tracks);
            Assert.Equal("T1", library.Tracks[0].Id);
        }

        [Fact]
        public void SelectedNode_OnNonGameNode_ClearsSelectedGameAndTracks()
        {
            var catalog = new Dictionary<string, GameDefinition>(StringComparer.Ordinal)
            {
                { "G1", MakeGame("G1", "After Burner II") },
            };
            var library = new LibraryViewModel(catalog, new MachineCatalogLookup());

            library.SelectedNode = library.DisplayNodes[0].Children[0].Children[0]; // system node, not a game
            Assert.Null(library.SelectedGame);
            Assert.Empty(library.Tracks);
        }
    }
}
