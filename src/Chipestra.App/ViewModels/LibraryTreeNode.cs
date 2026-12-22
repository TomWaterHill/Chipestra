// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System.Collections.ObjectModel;
using Chipestra.Core;

namespace Chipestra.App.ViewModels
{
    /// <summary>
    /// One node in the Library's hierarchical tree (Category-&gt;Manufacturer-&gt;System-&gt;Game).
    /// Category/Manufacturer/System (and, for consoles, publisher) nodes are pure grouping (<see cref="Game"/> is null); a Game
    /// node is always a leaf (<see cref="Children"/> stays empty).
    /// </summary>
    public sealed class LibraryTreeNode : ViewModelBase
    {
        public required string Header { get; init; }

        /// <summary>Non-null only on a leaf Game node.</summary>
        public GameDefinition? Game { get; init; }

        public ObservableCollection<LibraryTreeNode> Children { get; } = new();

        public bool IsGame => Game != null;

        private bool _isSelected;

        /// <summary>Two-way with TreeViewItem.IsSelected, so the library can re-select a game after the list is rebuilt.</summary>
        public bool IsSelected
        {
            get => _isSelected;
            set => SetField(ref _isSelected, value);
        }

        private bool _isExpanded;

        public bool IsExpanded
        {
            get => _isExpanded;
            set => SetField(ref _isExpanded, value);
        }

        // WPF's default TreeViewItem AutomationPeer falls back to DataContext.ToString() for its
        // accessible Name, so without this override every node would expose the C# type name.
        // MainWindow.xaml also binds AutomationProperties.Name to Header for the same reason.
        public override string ToString() => Header;
    }
}
