// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System;
using System.IO;
using System.Windows;
using Microsoft.Win32;
using Chipestra.App.Settings;
using Chipestra.App.ViewModels;
using Chipestra.Core;

namespace Chipestra.App
{
    /// <summary>
    /// Settings modal dialog. Folder picking and the OK/Cancel close behavior live here (view-layer
    /// concerns) rather than in <see cref="SettingsViewModel"/>, which only holds the edited values.
    /// </summary>
    public partial class SettingsWindow : Window
    {
        private readonly SettingsViewModel _viewModel;

        public SettingsWindow(SettingsViewModel viewModel)
        {
            InitializeComponent();
            _viewModel = viewModel;
            DataContext = _viewModel;
            SettingsTabs.SelectedIndex = 0;
            KeepTheHeightOfTheTallestTab();
        }

        // The window is sized to its content once, so every tab gets the height of the tallest one:
        // switching tabs then neither clips a tab nor moves the OK button.
        private void KeepTheHeightOfTheTallestTab()
        {
            double tallest = 0;
            foreach (object item in SettingsTabs.Items)
            {
                if (item is System.Windows.Controls.TabItem { Content: FrameworkElement content })
                {
                    content.Measure(new Size(TabContentWidth, double.PositiveInfinity));
                    tallest = Math.Max(tallest, content.DesiredSize.Height);
                }
            }

            SettingsTabs.MinHeight = tallest + TabHeaderAndBorderHeight;
        }

        // Window width 500 minus the window margin (2 x 24) and the tab border.
        internal const double TabContentWidth = 500 - 48 - 2;
        internal const double TabHeaderAndBorderHeight = 34;

        private void BrowseButton_Click(object sender, RoutedEventArgs e)
        {
            var dialog = new OpenFolderDialog
            {
                Title = "Select ROM Root",
            };
            if (!string.IsNullOrWhiteSpace(_viewModel.RomRoot))
            {
                dialog.InitialDirectory = _viewModel.RomRoot;
            }

            if (dialog.ShowDialog(this) == true)
            {
                _viewModel.RomRoot = dialog.FolderName;
            }
        }

        private void XmlFolderBrowseButton_Click(object sender, RoutedEventArgs e)
        {
            var dialog = new OpenFolderDialog
            {
                Title = "Select XML Folder",
            };
            string current = _viewModel.XmlFolderEffective;
            if (Directory.Exists(current))
            {
                dialog.InitialDirectory = current;
            }

            if (dialog.ShowDialog(this) == true)
            {
                _viewModel.XmlFolder = dialog.FolderName;
            }
        }

        // Reads the XML in the chosen folder again right away (playback stops, the Library is rebuilt). The folder is
        // kept even if Cancel is pressed afterwards, because the Library now shows its games.
        private void ReloadXmlButton_Click(object sender, RoutedEventArgs e)
        {
            if (_viewModel.ReloadXmlHandler == null)
            {
                return;
            }

            GameDefinitionLoadResult result = _viewModel.ReloadXmlHandler(_viewModel.XmlFolder);
            _viewModel.XmlReloadStatus = XmlLoadErrorMessage.BuildReloadStatus(result);
            if (result.Failures.Count > 0)
            {
                MessageBox.Show(
                    this,
                    XmlLoadErrorMessage.Build(result.Failures),
                    XmlLoadErrorMessage.Title,
                    MessageBoxButton.OK,
                    MessageBoxImage.Warning);
            }
        }

        private void OkButton_Click(object sender, RoutedEventArgs e)
        {
            DialogResult = true;
            Close();
        }

        private void CancelButton_Click(object sender, RoutedEventArgs e)
        {
            DialogResult = false;
            Close();
        }

        // The License window shows THIRD-PARTY-NOTICES.md, licenses/*.txt and LICENSE, all shipped
        // next to the EXE (see LicenseTextBuilder); the version heading is formatted by VersionFormatter.
        private void LicenseButton_Click(object sender, RoutedEventArgs e)
        {
            string licenseText = LicenseTextBuilder.BuildLicenseText(AppContext.BaseDirectory);
            string versionText = $"Chipestra {VersionFormatter.CurrentDisplay()}";

            var licenseWindow = new LicenseWindow(versionText, licenseText) { Owner = this };
            licenseWindow.ShowDialog();
        }
    }
}
