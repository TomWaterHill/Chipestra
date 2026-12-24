// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System;
using System.Collections.Specialized;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Interop;
using System.Windows.Media;
using Chipestra.App.Settings;
using Chipestra.App.ViewModels;
using Chipestra.Core;

namespace Chipestra.App
{
    public partial class MainWindow : Window
    {
        // 1% of Pan's -1..+1 range per wheel notch, i.e. one degree of needle movement.
        private const double PanWheelStep = 0.01;

        private readonly MainViewModel _viewModel;

        public MainWindow(MainViewModel viewModel)
        {
            InitializeComponent();
            Title = $"Chipestra {Chipestra.App.Settings.VersionFormatter.CurrentDisplay()}";
            _viewModel = viewModel;
            DataContext = _viewModel;
            RestoreWindowBounds(_viewModel.CurrentSettings);
            RestoreLibraryColumnWidth(_viewModel.CurrentSettings);
            // Rebind clears the strip list whenever a game is loaded or switched, so a Reset means a different game:
            // go back to the first channel. Selecting another track of the loaded game never rebinds, so the
            // scroll position stays.
            _viewModel.ChannelMixer.Channels.CollectionChanged += (_, e) =>
            {
                if (e.Action == NotifyCollectionChangedAction.Reset)
                {
                    ChannelStripsScrollViewer.ScrollToHorizontalOffset(0);
                }
            };
            // Each game keeps its own place in the track list: report the position when its list is left and go back to it.
            _viewModel.Library.TrackListLeaving += gameId =>
            {
                if (FindScrollViewer(TrackListView) is ScrollViewer viewer)
                {
                    _viewModel.Library.RememberScrollOffset(gameId, viewer.VerticalOffset);
                }
            };
            _viewModel.Library.TrackListShown += offset =>
            {
                TrackListView.UpdateLayout();
                if (FindScrollViewer(TrackListView) is ScrollViewer viewer)
                {
                    viewer.ScrollToVerticalOffset(offset);
                }
            };
            SourceInitialized += (_, _) => (PresentationSource.FromVisual(this) as HwndSource)?.AddHook(WindowHook);
            Closed += (_, _) => _viewModel.Dispose();
            Closing += (_, _) =>
            {
                SaveWindowBounds();
                SaveLibraryColumnWidth();
            };
        }

        private static ScrollViewer? FindScrollViewer(DependencyObject parent)
        {
            for (int i = 0; i < VisualTreeHelper.GetChildrenCount(parent); i++)
            {
                DependencyObject child = VisualTreeHelper.GetChild(parent, i);
                if ((child as ScrollViewer ?? FindScrollViewer(child)) is ScrollViewer found)
                {
                    return found;
                }
            }
            return null;
        }

        private void TrackItem_MouseLeftButtonUp(object sender, MouseButtonEventArgs e)
        {
            if (sender is FrameworkElement { DataContext: TrackDefinition track })
            {
                _viewModel.ActivateTrack(track);
            }
        }

        private void TrackListView_KeyDown(object sender, KeyEventArgs e)
        {
            if (e.Key == Key.Enter && _viewModel.Library.SelectedTrack is TrackDefinition track)
            {
                _viewModel.ActivateTrack(track);
                e.Handled = true;
            }
        }

        // Restores the previous session's window size/position if saved (all four properties are null on first run).
        private void RestoreWindowBounds(AppSettings settings)
        {
            if (settings.WindowWidth is double width && settings.WindowHeight is double height)
            {
                Width = Math.Max(MinWidth, width);
                Height = Math.Max(MinHeight, height);
            }
            // Left/Top are restored independently of Width/Height, and only
            // if they'd still land the window (mostly) on some current
            // monitor - a saved position from a since-removed second monitor
            // would otherwise put the window somewhere the user can't see or
            // reach it. Falling back to WPF's own default placement in that
            // case is safer than restoring a bad position.
            if (settings.WindowLeft is double left && settings.WindowTop is double top
                && WindowBoundsValidator.ShouldRestorePosition(left, top, SystemParameters.VirtualScreenWidth, SystemParameters.VirtualScreenHeight))
            {
                WindowStartupLocation = WindowStartupLocation.Manual;
                Left = left;
                Top = top;
            }
        }

        // Persists the window bounds directly to the shared AppSettings, so the size sticks even if Settings is never opened.
        // Skipped while maximized/minimized: that geometry is not the size to restore.
        private void SaveWindowBounds()
        {
            if (WindowState != WindowState.Normal)
            {
                return;
            }
            AppSettings settings = _viewModel.CurrentSettings;
            settings.WindowWidth = Width;
            settings.WindowHeight = Height;
            settings.WindowLeft = Left;
            settings.WindowTop = Top;
            AppSettingsStore.Save(settings);
        }

        // Restores the Library/track-list splitter position (the Library tree column's width).
        // Runs after RestoreWindowBounds so Width already reflects any restored window size.
        private void RestoreLibraryColumnWidth(AppSettings settings)
        {
            if (settings.LibraryColumnWidth is double width
                && WindowBoundsValidator.ShouldRestoreLibraryColumnWidth(width, Width))
            {
                LibraryColumn.Width = new GridLength(width);
            }
        }

        // Persists the splitter position; unlike the window bounds, WindowState does not affect this column's width.
        private void SaveLibraryColumnWidth()
        {
            AppSettings settings = _viewModel.CurrentSettings;
            settings.LibraryColumnWidth = LibraryColumn.Width.Value;
            AppSettingsStore.Save(settings);
        }

        // TreeView.SelectedItem is read-only and cannot be bound TwoWay, so the selection is pushed into the ViewModel here.
        private void LibraryTreeView_SelectedItemChanged(object sender, RoutedPropertyChangedEventArgs<object> e)
        {
            _viewModel.Library.SelectedNode = e.NewValue as LibraryTreeNode;
        }

        // Wheel over the strips scrolls the row sideways; the PAN knob keeps the plain wheel (it changes Pan), and
        // Shift+wheel scrolls sideways even over a knob.
        private void ChannelStrips_PreviewMouseWheel(object sender, MouseWheelEventArgs e)
        {
            bool shift = (Keyboard.Modifiers & ModifierKeys.Shift) != 0;
            if (!shift && IsOverPanKnob(e.OriginalSource as DependencyObject))
            {
                return;
            }
            // Wheel away from the user (positive) moves toward the first channel.
            ScrollChannelStrips(e.Delta, towardEnd: false);
            e.Handled = true;
        }

        private static bool IsOverPanKnob(DependencyObject? element)
        {
            while (element != null)
            {
                if (element is FrameworkElement { Tag: "PanKnob" })
                {
                    return true;
                }
                element = element is Visual
                    ? VisualTreeHelper.GetParent(element)
                    : LogicalTreeHelper.GetParent(element);
            }
            return false;
        }

        private void ScrollChannelStrips(int delta, bool towardEnd)
        {
            ScrollViewer viewer = ChannelStripsScrollViewer;
            viewer.ScrollToHorizontalOffset(ChannelStripScrolling.NextOffset(
                viewer.HorizontalOffset, delta, towardEnd, viewer.ExtentWidth, viewer.ViewportWidth));
        }

        // The tilt wheel sends WM_MOUSEHWHEEL, which WPF does not turn into an event.
        private IntPtr WindowHook(IntPtr hwnd, int msg, IntPtr wParam, IntPtr lParam, ref bool handled)
        {
            if (msg == ChannelStripScrolling.WmMouseHWheel && ChannelStripsScrollViewer.IsMouseOver)
            {
                ScrollChannelStrips(ChannelStripScrolling.TiltDeltaFromWParam(wParam.ToInt64()), towardEnd: true);
                handled = true;
            }
            return IntPtr.Zero;
        }

        // The PAN knob is changed only by mouse wheel. A grayed-out (inactive) strip is disabled and gets no input events,
        // so no IsActive check is needed here.
        private void Knob_MouseWheel(object sender, MouseWheelEventArgs e)
        {
            if (sender is FrameworkElement { DataContext: ChannelStripViewModel strip })
            {
                strip.Pan += e.Delta > 0 ? PanWheelStep : -PanWheelStep;
                e.Handled = true;
            }
        }

        private void SettingsButton_Click(object sender, RoutedEventArgs e)
        {
            var settingsViewModel = new SettingsViewModel(_viewModel.CurrentSettings);
            settingsViewModel.ReloadXmlHandler = folder => _viewModel.ReloadXml(folder);
            var settingsWindow = new SettingsWindow(settingsViewModel) { Owner = this };
            bool? result = settingsWindow.ShowDialog();
            if (result == true)
            {
                GameDefinitionLoadResult? reloaded = _viewModel.ApplySettings(settingsViewModel.ToAppSettings());
                if (reloaded != null && reloaded.Failures.Count > 0)
                {
                    MessageBox.Show(
                        this,
                        XmlLoadErrorMessage.Build(reloaded.Failures),
                        XmlLoadErrorMessage.Title,
                        MessageBoxButton.OK,
                        MessageBoxImage.Warning);
                }
            }
        }
    }
}
