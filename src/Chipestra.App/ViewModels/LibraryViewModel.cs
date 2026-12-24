// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using Chipestra.Core;

namespace Chipestra.App.ViewModels
{
    /// <summary>
    /// Library screen state: builds the hierarchical Category-&gt;Manufacturer-&gt;System-&gt;Game
    /// tree from a game definition catalog once at construction (console systems have one more level,
    /// the publisher, between the system and its games).
    /// </summary>
    public sealed class LibraryViewModel : ViewModelBase
    {
        private readonly MachineCatalogLookup _machines;

        public IReadOnlyDictionary<string, GameDefinition> Catalog { get; private set; }

        /// <summary>
        /// What <c>LibraryTreeView</c> shows: the hierarchy roots.
        /// </summary>
        public ObservableCollection<LibraryTreeNode> DisplayNodes { get; } = new();

        private LibraryTreeNode? _selectedNode;

        /// <summary>
        /// Set by MainWindow's TreeView.SelectedItemChanged handler - WPF's
        /// TreeView.SelectedItem is a read-only DependencyProperty (unlike
        /// ListBox.SelectedItem), so it can't be bound TwoWay directly.
        /// </summary>
        public LibraryTreeNode? SelectedNode
        {
            get => _selectedNode;
            set
            {
                if (SetField(ref _selectedNode, value))
                {
                    OnSelectedNodeChanged();
                }
            }
        }

        private GameDefinition? _selectedGame;

        /// <summary>The Game the current <see cref="SelectedNode"/> belongs to, or null if it isn't (or isn't) a Game node.</summary>
        public GameDefinition? SelectedGame
        {
            get => _selectedGame;
            private set => SetField(ref _selectedGame, value);
        }

        /// <summary>The selected Game's tracks (its &lt;tracks&gt;), for TrackListView's ItemsSource.</summary>
        public ObservableCollection<TrackDefinition> Tracks { get; } = new();

        private TrackDefinition? _selectedTrack;

        /// <summary>Bound TwoWay to TrackListView.SelectedItem (ListView.SelectedItem does support binding, unlike TreeView's).</summary>
        /// <summary>
        /// The longest track id of the listed game. The list reserves its width (in a fixed-pitch font) for every row,
        /// so the titles start in one column.
        /// </summary>
        public string TrackIdSample
        {
            get => _trackIdSample;
            private set => SetField(ref _trackIdSample, value);
        }

        private string _trackIdSample = "";

        public TrackDefinition? SelectedTrack
        {
            get => _selectedTrack;
            set
            {
                if (SetField(ref _selectedTrack, value) && value != null && !IsRestoringSelection && SelectedGame != null)
                {
                    ViewOf(SelectedGame.GameId).TrackId = value.Id;
                }
            }
        }

        // The last selected track and the scroll position of the track list, per game, while the application runs.
        private sealed class TrackListState
        {
            public string? TrackId;
            public double ScrollOffset;
        }

        private readonly Dictionary<string, TrackListState> _trackLists = new(StringComparer.Ordinal);

        private TrackListState ViewOf(string gameId)
        {
            if (!_trackLists.TryGetValue(gameId, out TrackListState? state))
            {
                state = new TrackListState();
                _trackLists[gameId] = state;
            }
            return state;
        }

        /// <summary>True while <see cref="SelectedTrack"/> is being put back to the game's last one: that only shows the selection, it does not play it.</summary>
        public bool IsRestoringSelection { get; private set; }

        /// <summary>Raised with the game id before its track list is replaced, so that the view can report its scroll position.</summary>
        public event Action<string>? TrackListLeaving;

        /// <summary>Raised after a game's track list is shown, with the scroll position to go to (0 for a game shown the first time).</summary>
        public event Action<double>? TrackListShown;

        public void RememberScrollOffset(string gameId, double offset) => ViewOf(gameId).ScrollOffset = offset;

        public LibraryViewModel(IReadOnlyDictionary<string, GameDefinition> catalog, MachineCatalogLookup machines)
        {
            Catalog = catalog;
            _machines = machines;
            foreach (LibraryTreeNode root in BuildTree(catalog, machines))
            {
                DisplayNodes.Add(root);
            }
        }

        /// <summary>
        /// Replaces the catalog and rebuilds the tree and the track list. The game that was selected stays selected
        /// (with its new definition) if the new catalog still has its id; otherwise nothing is selected.
        /// Returns whether the previously selected game was kept (false also when nothing was selected).
        /// </summary>
        public bool ReplaceCatalog(IReadOnlyDictionary<string, GameDefinition> catalog)
        {
            ArgumentNullException.ThrowIfNull(catalog);
            string? selectedId = SelectedGame?.GameId;

            SelectedNode = null;
            Catalog = catalog;
            OnPropertyChanged(nameof(Catalog));
            DisplayNodes.Clear();
            foreach (LibraryTreeNode root in BuildTree(catalog, _machines))
            {
                DisplayNodes.Add(root);
            }

            if (selectedId == null)
            {
                return false;
            }
            var path = new List<LibraryTreeNode>();
            foreach (LibraryTreeNode root in DisplayNodes)
            {
                if (FindGame(root, selectedId, path))
                {
                    foreach (LibraryTreeNode ancestor in path.Take(path.Count - 1))
                    {
                        ancestor.IsExpanded = true;
                    }
                    LibraryTreeNode node = path[^1];
                    node.IsSelected = true;
                    SelectedNode = node;
                    return true;
                }
            }
            return false;
        }

        private static bool FindGame(LibraryTreeNode node, string gameId, List<LibraryTreeNode> path)
        {
            path.Add(node);
            if (node.Game != null && string.Equals(node.Game.GameId, gameId, StringComparison.Ordinal))
            {
                return true;
            }
            foreach (LibraryTreeNode child in node.Children)
            {
                if (FindGame(child, gameId, path))
                {
                    return true;
                }
            }
            path.RemoveAt(path.Count - 1);
            return false;
        }

        private static List<LibraryTreeNode> BuildTree(
            IReadOnlyDictionary<string, GameDefinition> catalog, MachineCatalogLookup machines)
        {
            // Category -> Manufacturer -> System, each level built up as we walk
            // the catalog once; Category/Manufacturer sorted for a stable,
            // predictable tree order (games within a System keep catalog order,
            // already Title-sorted below).
            var categories = new SortedDictionary<string, Dictionary<string, Dictionary<string, LibraryTreeNode>>>(StringComparer.Ordinal);
            var gameNodes = new List<(string, LibraryTreeNode)>();
            // Console systems get one more level between the system and its games: the publisher
            // (<game manufacturer="...">, "Unknown" when the XML names none).
            var publishersBySystem = new Dictionary<LibraryTreeNode, SortedDictionary<string, LibraryTreeNode>>();

            foreach (GameDefinition game in catalog.Values.OrderBy(g => g.Title, StringComparer.OrdinalIgnoreCase))
            {
                MachineInfo? machine = machines.Find(game.MachineId);
            // An arcade game is listed under its own maker (<game manufacturer="...">), which may not be the maker
            // of the board; without one, under the board's maker. A console game is listed under the console's maker.
                string category = !string.IsNullOrEmpty(machine?.Category) ? machine.Value.Category : "ARCADE";
                string manufacturer = !string.IsNullOrEmpty(machine?.Manufacturer) ? machine.Value.Manufacturer : "Unknown";
                if (!string.Equals(category, "CONSOLE", StringComparison.OrdinalIgnoreCase) && !string.IsNullOrWhiteSpace(game.Manufacturer))
                {
                    manufacturer = game.Manufacturer.Trim();
                }
                string system = game.SystemName(!string.IsNullOrEmpty(machine?.DisplayName) ? machine.Value.DisplayName : game.MachineId);

                if (!categories.TryGetValue(category, out Dictionary<string, Dictionary<string, LibraryTreeNode>>? manufacturers))
                {
                    manufacturers = new Dictionary<string, Dictionary<string, LibraryTreeNode>>(StringComparer.OrdinalIgnoreCase);
                    categories[category] = manufacturers;
                }
                if (!manufacturers.TryGetValue(manufacturer, out Dictionary<string, LibraryTreeNode>? systems))
                {
                    systems = new Dictionary<string, LibraryTreeNode>(StringComparer.Ordinal);
                    manufacturers[manufacturer] = systems;
                }
                if (!systems.TryGetValue(system, out LibraryTreeNode? systemNode))
                {
                    systemNode = new LibraryTreeNode { Header = system };
                    systems[system] = systemNode;
                }

                var gameNode = new LibraryTreeNode { Header = game.Title, Game = game };
                if (string.Equals(category, "CONSOLE", StringComparison.OrdinalIgnoreCase))
                {
                    string publisher = string.IsNullOrWhiteSpace(game.Manufacturer) ? "Unknown" : game.Manufacturer.Trim();
                    if (!publishersBySystem.TryGetValue(systemNode, out SortedDictionary<string, LibraryTreeNode>? publishers))
                    {
                        publishers = new SortedDictionary<string, LibraryTreeNode>(StringComparer.OrdinalIgnoreCase);
                        publishersBySystem[systemNode] = publishers;
                    }
                    if (!publishers.TryGetValue(publisher, out LibraryTreeNode? publisherNode))
                    {
                        publisherNode = new LibraryTreeNode { Header = publisher };
                        publishers[publisher] = publisherNode;
                    }
                    publisherNode.Children.Add(gameNode);
                }
                else
                {
                    systemNode.Children.Add(gameNode);
                }
                gameNodes.Add((game.Title, gameNode));
            }

            var roots = new List<LibraryTreeNode>();
            foreach ((string categoryName, Dictionary<string, Dictionary<string, LibraryTreeNode>> manufacturers) in categories)
            {
                var categoryNode = new LibraryTreeNode { Header = categoryName };
                foreach ((string manufacturerName, Dictionary<string, LibraryTreeNode> systems) in
                         manufacturers.OrderBy(kv => kv.Key, StringComparer.OrdinalIgnoreCase))
                {
                    var manufacturerNode = new LibraryTreeNode { Header = manufacturerName };
                    foreach ((string _, LibraryTreeNode systemNode) in systems.OrderBy(kv => kv.Key, StringComparer.OrdinalIgnoreCase))
                    {
                        if (publishersBySystem.TryGetValue(systemNode, out SortedDictionary<string, LibraryTreeNode>? publishers))
                        {
                            foreach (LibraryTreeNode publisherNode in publishers.Values)
                            {
                                systemNode.Children.Add(publisherNode);
                            }
                        }
                        manufacturerNode.Children.Add(systemNode);
                    }
                    categoryNode.Children.Add(manufacturerNode);
                }
                roots.Add(categoryNode);
            }

            return roots;
        }

        private void OnSelectedNodeChanged()
        {
            if (SelectedGame != null)
            {
                TrackListLeaving?.Invoke(SelectedGame.GameId);
            }
            SelectedTrack = null;
            Tracks.Clear();
            if (_selectedNode?.Game is GameDefinition game)
            {
                SelectedGame = game;
                foreach (TrackDefinition track in game.Tracks)
                {
                    Tracks.Add(track);
                }
            }
            else
            {
                SelectedGame = null;
            }
            TrackIdSample = Tracks.Select(t => t.Id).OrderByDescending(id => id.Length).FirstOrDefault() ?? "";
            if (SelectedGame != null)
            {
                TrackListState state = ViewOf(SelectedGame.GameId);
                IsRestoringSelection = true;
                SelectedTrack = SelectedGame.Tracks.FirstOrDefault(t => t.Id == state.TrackId);
                IsRestoringSelection = false;
                TrackListShown?.Invoke(state.ScrollOffset);
            }
        }
    }
}
