// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System;
using System.Linq;
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using Chipestra.App.Settings;
using Chipestra.App.ViewModels;
using Xunit;

namespace Chipestra.App.Tests
{
    // The Settings window groups its values in tabs: it always opens on the first one, every control is still
    // bound to the view model, and the window stays low enough for a small screen.
    public sealed class SettingsWindowTabsTests
    {
        private static T OnStaThread<T>(Func<T> body)
        {
            T result = default!;
            Exception? failure = null;
            var thread = new Thread(() =>
            {
                try
                {
                    if (Application.Current == null)
                    {
                        var app = new Application { ShutdownMode = ShutdownMode.OnExplicitShutdown };
                        app.Resources.MergedDictionaries.Add(new ResourceDictionary
                        {
                            Source = new Uri("pack://application:,,,/Chipestra;component/Themes/DarkTheme.xaml"),
                        });
                    }

                    result = body();
                }
                catch (Exception ex)
                {
                    failure = ex;
                }
            });
            thread.SetApartmentState(ApartmentState.STA);
            thread.Start();
            thread.Join();
            if (failure != null)
            {
                throw new InvalidOperationException("STA body failed", failure);
            }

            return result;
        }

        [Fact]
        public void TheWindowOpensOnTheFoldersTabAndHoldsEveryControl()
        {
            var info = OnStaThread(() =>
            {
                var window = new SettingsWindow(new SettingsViewModel(new AppSettings()));
                var tabs = (TabControl)window.FindName("SettingsTabs");
                tabs.SelectedIndex = 3; // a previous tab is not remembered by a new window
                var second = new SettingsWindow(new SettingsViewModel(new AppSettings()));
                var secondTabs = (TabControl)second.FindName("SettingsTabs");
                string[] headers = tabs.Items.Cast<TabItem>().Select(t => (string)t.Header).ToArray();
                bool all = new[]
                {
                    "RomRootTextBox", "BrowseButton", "XmlFolderTextBox", "XmlFolderBrowseButton", "ReloadXmlButton",
                    "AnalogFilterComboBox", "LevelMatchingCheckBox", "OutputKindComboBox", "OutputRateComboBox",
                }.All(n => window.FindName(n) != null);
                bool okOutside = tabs.Items.Cast<TabItem>().All(t => !IsInside(t, window.FindName("OkButton")));
                window.Show();
                window.UpdateLayout();
                double height = window.ActualHeight;
                window.Close();
                second.Close();
                return (headers, secondTabs.SelectedIndex, all, okOutside, height);
            });

            Assert.Equal(new[] { "Folders", "Mega Drive", "Loudness", "Audio" }, info.headers);
            Assert.Equal(0, info.Item2);
            Assert.True(info.all);
            Assert.True(info.okOutside);
            Assert.InRange(info.height, 200, 520);
            Console.WriteLine("Settings window height: " + info.height);
        }

        private static bool IsInside(TabItem tab, object? element)
        {
            return element is DependencyObject d && tab.Content is DependencyObject root && IsAncestor(root, d);
        }

        private static bool IsAncestor(DependencyObject root, DependencyObject node)
        {
            for (DependencyObject? n = node; n != null; n = System.Windows.Media.VisualTreeHelper.GetParent(n) ?? LogicalTreeHelper.GetParent(n))
            {
                if (n == root)
                {
                    return true;
                }
            }

            return false;
        }
    }
}
