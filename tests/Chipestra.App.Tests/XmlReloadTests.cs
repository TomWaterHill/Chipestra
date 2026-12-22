// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Chipestra.App.Settings;
using Chipestra.App.ViewModels;
using Chipestra.Core;
using Xunit;

namespace Chipestra.App.Tests
{
    // "Reload XML": the XML Folder setting and rebuilding the Library from a folder, against temporary folders
    // (TEST_MACHINE needs no ROM or audio device; settings and the log go to in-memory sinks, not the user's files).
    public sealed class XmlReloadTests : IDisposable
    {
        private readonly string _root = Path.Combine(Path.GetTempPath(), "chipestra-xml-reload-" + Guid.NewGuid().ToString("N"));
        private readonly List<string> _logLines = new();
        private readonly List<AppSettings> _saved = new();

        public XmlReloadTests()
        {
            Directory.CreateDirectory(_root);
        }

        public void Dispose()
        {
            try
            {
                Directory.Delete(_root, recursive: true);
            }
            catch (IOException)
            {
            }
        }

        private static string GameXml(string id, string title, params string[] trackIds)
        {
            string tracks = string.Join("", trackIds.Select(t => $"<track id=\"{t}\" command=\"1\" title=\"Song {t}\"/>"));
            return $"<chipestra><game id=\"{id}\" title=\"{title}\" machine=\"TEST_MACHINE\" variant=\"STANDARD\">" +
                   $"<resources></resources><tracks>{tracks}</tracks></game></chipestra>";
        }

        private string Folder(string name)
        {
            string path = Path.Combine(_root, name);
            Directory.CreateDirectory(path);
            return path;
        }

        private static void Write(string folder, string relative, string text)
        {
            string path = Path.Combine(folder, relative);
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            File.WriteAllText(path, text);
        }

        private MainViewModel NewViewModel(string folder, out GameDefinitionLoadResult initial, AppSettings? settings = null)
        {
            initial = GameDefinitionCatalog.LoadDirectory(folder);
            var machines = new MachineCatalogLookup();
            var library = new LibraryViewModel(initial.Catalog, machines);
            var vm = new MainViewModel(library, machines, settings ?? new AppSettings { XmlFolder = folder }, _logLines.Add, _saved.Add);
            vm.NoteLoadedXmlFolder(folder, initial);
            return vm;
        }

        private static List<string> GameTitles(LibraryViewModel library)
        {
            var titles = new List<string>();
            void Walk(LibraryTreeNode node)
            {
                if (node.IsGame)
                {
                    titles.Add(node.Header);
                }
                foreach (LibraryTreeNode child in node.Children)
                {
                    Walk(child);
                }
            }
            foreach (LibraryTreeNode root in library.DisplayNodes)
            {
                Walk(root);
            }
            titles.Sort(StringComparer.Ordinal);
            return titles;
        }

        [Fact]
        public void XmlFolderSetting_EmptyOrBlank_UsesTheXmlFolderNextToTheApplication()
        {
            string expected = Path.Combine(AppContext.BaseDirectory, "xml");
            Assert.Equal(expected, XmlFolderSetting.Resolve(null));
            Assert.Equal(expected, XmlFolderSetting.Resolve(""));
            Assert.Equal(expected, XmlFolderSetting.Resolve("   "));
            Assert.Equal(expected, XmlFolderSetting.DefaultFolder);
            Assert.Equal(@"D:\Other\xml", XmlFolderSetting.Resolve(@" D:\Other\xml "));
        }

        [Fact]
        public void SettingsViewModel_XmlFolder_RoundTripsAndEmptyBecomesTheDefault()
        {
            var vm = new SettingsViewModel(new AppSettings { XmlFolder = @"C:\Definitions" });
            Assert.Equal(@"C:\Definitions", vm.XmlFolder);
            Assert.Equal(@"C:\Definitions", vm.ToAppSettings().XmlFolder);

            vm.XmlFolder = "  ";
            Assert.Null(vm.ToAppSettings().XmlFolder);
            Assert.Equal(XmlFolderSetting.DefaultFolder, vm.XmlFolderEffective);

            Assert.Null(new SettingsViewModel(new AppSettings()).XmlFolder);
        }

        [Fact]
        public void AppSettings_XmlFolder_IsReadFromAndWrittenToJson_AndMissingMeansDefault()
        {
            string json = System.Text.Json.JsonSerializer.Serialize(new AppSettings { XmlFolder = @"C:\Definitions" });
            Assert.Equal(@"C:\Definitions", System.Text.Json.JsonSerializer.Deserialize<AppSettings>(json)!.XmlFolder);
            Assert.Null(System.Text.Json.JsonSerializer.Deserialize<AppSettings>("{\"RomRoot\":\"x\"}")!.XmlFolder);
        }

        [Fact]
        public void Reload_AddedChangedAndRemovedFiles_RebuildTheLibrary()
        {
            string folder = Folder("a");
            Write(folder, "one.xml", GameXml("g1", "Game One", "t1"));
            Write(folder, "sub/two.xml", GameXml("g2", "Game Two", "t1"));
            MainViewModel vm = NewViewModel(folder, out _);
            Assert.Equal(new[] { "Game One", "Game Two" }, GameTitles(vm.Library));

            Write(folder, "three.xml", GameXml("g3", "Game Three", "t1"));
            Write(folder, "one.xml", GameXml("g1", "Game One Renamed", "t1", "t2"));
            File.Delete(Path.Combine(folder, "sub", "two.xml"));
            GameDefinitionLoadResult result = vm.ReloadXml(folder);

            Assert.Empty(result.Failures);
            Assert.Equal(new[] { "Game One Renamed", "Game Three" }, GameTitles(vm.Library));
            Assert.Equal(2, vm.Library.Catalog["g1"].Tracks.Count);
            Assert.DoesNotContain("g2", vm.Library.Catalog.Keys);
        }

        [Fact]
        public void Reload_SwitchingFolder_ReadsTheOtherFolderAndSavesIt()
        {
            string a = Folder("a");
            string b = Folder("b");
            Write(a, "one.xml", GameXml("g1", "Game One", "t1"));
            Write(b, "x.xml", GameXml("gx", "Game X", "t1"));
            Write(b, "y.xml", GameXml("gy", "Game Y", "t1"));
            MainViewModel vm = NewViewModel(a, out _);

            vm.ReloadXml(b);

            Assert.Equal(new[] { "Game X", "Game Y" }, GameTitles(vm.Library));
            Assert.Equal(b, vm.CurrentSettings.XmlFolder);
            Assert.Equal(b, _saved[^1].XmlFolder);

            vm.ReloadXml(null);   // back to the default folder: the setting becomes "not set"
            Assert.Null(vm.CurrentSettings.XmlFolder);
        }

        [Fact]
        public void Reload_AFileWithAnErrorIsLeftOut_TheOthersLoad_AndTheErrorIsReportedAndLogged()
        {
            string folder = Folder("a");
            Write(folder, "good.xml", GameXml("g1", "Good Game", "t1"));
            Write(folder, "broken.xml", "<chipestra><game id=\"g2\" title=\"Broken\" machine=\"TEST_MACHINE\" variant=\"STANDARD\"><tracks><track command=\"1\"/></tracks></game></chipestra>");
            Write(folder, "sub/notxml.xml", "this is not xml");
            MainViewModel vm = NewViewModel(folder, out _);

            GameDefinitionLoadResult result = vm.ReloadXml(folder);

            Assert.Equal(new[] { "Good Game" }, GameTitles(vm.Library));
            Assert.Equal(new[] { "broken.xml", "sub/notxml.xml" }, result.Failures.Select(f => f.FileName).ToArray());
            Assert.All(result.Failures, f => Assert.False(string.IsNullOrWhiteSpace(f.Reason)));
            Assert.Contains("missing required attribute 'id'", result.Failures[0].Reason);

            string message = XmlLoadErrorMessage.Build(result.Failures);
            Assert.Contains("broken.xml", message);
            Assert.Contains("sub/notxml.xml", message);
            Assert.Equal("Loaded 1 game. 2 files could not be loaded.", XmlLoadErrorMessage.BuildReloadStatus(result));

            Assert.Contains(_logLines, l => l.StartsWith("Reloaded XML from ") && l.Contains("1 games, 2 files with errors"));
            Assert.Contains(_logLines, l => l.Contains("broken.xml") && l.Contains("missing required attribute 'id'"));
        }

        [Fact]
        public void Reload_AFileThatBecomesBroken_DropsOnlyThatGame()
        {
            string folder = Folder("a");
            Write(folder, "one.xml", GameXml("g1", "Game One", "t1"));
            Write(folder, "two.xml", GameXml("g2", "Game Two", "t1"));
            MainViewModel vm = NewViewModel(folder, out _);

            Write(folder, "two.xml", "<chipestra><game");   // saved half-way
            GameDefinitionLoadResult result = vm.ReloadXml(folder);

            Assert.Equal(new[] { "Game One" }, GameTitles(vm.Library));
            Assert.Equal("two.xml", Assert.Single(result.Failures).FileName);
        }

        [Fact]
        public void Reload_AMissingFolder_IsOneErrorAndAnEmptyLibrary()
        {
            string folder = Folder("a");
            Write(folder, "one.xml", GameXml("g1", "Game One", "t1"));
            MainViewModel vm = NewViewModel(folder, out _);

            GameDefinitionLoadResult result = vm.ReloadXml(Path.Combine(_root, "does-not-exist"));

            Assert.Single(result.Failures);
            Assert.Empty(GameTitles(vm.Library));
        }

        [Fact]
        public void Reload_TheSelectedGameStaysSelectedWithItsNewDefinition()
        {
            string folder = Folder("a");
            Write(folder, "one.xml", GameXml("g1", "Game One", "t1"));
            Write(folder, "two.xml", GameXml("g2", "Game Two", "t1"));
            MainViewModel vm = NewViewModel(folder, out _);
            LibraryTreeNode node = FindGameNode(vm.Library, "g2");
            vm.Library.SelectedNode = node;
            Assert.Equal("g2", vm.Library.SelectedGame!.GameId);

            Write(folder, "two.xml", GameXml("g2", "Game Two New Title", "t1", "t2", "t3"));
            vm.ReloadXml(folder);

            Assert.Equal("g2", vm.Library.SelectedGame!.GameId);
            Assert.Equal("Game Two New Title", vm.Library.SelectedGame.Title);
            Assert.Equal(3, vm.Library.Tracks.Count);
            Assert.True(vm.Library.SelectedNode!.IsSelected);
            Assert.Null(vm.Library.SelectedTrack);
            Assert.Same(vm.Library.Catalog["g2"], vm.Library.SelectedGame);
        }

        [Fact]
        public void Reload_TheSelectedGameIsGone_NothingIsSelected()
        {
            string folder = Folder("a");
            Write(folder, "one.xml", GameXml("g1", "Game One", "t1"));
            Write(folder, "two.xml", GameXml("g2", "Game Two", "t1"));
            MainViewModel vm = NewViewModel(folder, out _);
            vm.Library.SelectedNode = FindGameNode(vm.Library, "g2");

            File.Delete(Path.Combine(folder, "two.xml"));
            vm.ReloadXml(folder);

            Assert.Null(vm.Library.SelectedGame);
            Assert.Null(vm.Library.SelectedNode);
            Assert.Empty(vm.Library.Tracks);
            Assert.Equal("-", vm.GameText);
            Assert.False(vm.CanPlay);
        }

        [Fact]
        public void ApplySettings_ANewXmlFolder_ReadsItOnce()
        {
            string a = Folder("a");
            string b = Folder("b");
            Write(a, "one.xml", GameXml("g1", "Game One", "t1"));
            Write(b, "x.xml", GameXml("gx", "Game X", "t1"));
            MainViewModel vm = NewViewModel(a, out _);

            Assert.Null(vm.ApplySettings(new AppSettings { XmlFolder = a }));   // same folder: nothing is read
            GameDefinitionLoadResult? result = vm.ApplySettings(new AppSettings { XmlFolder = b });

            Assert.NotNull(result);
            Assert.Equal(new[] { "Game X" }, GameTitles(vm.Library));
            Assert.Null(vm.ApplySettings(new AppSettings { XmlFolder = b }));   // the reload button already read it
        }

        private static LibraryTreeNode FindGameNode(LibraryViewModel library, string gameId)
        {
            LibraryTreeNode? Find(LibraryTreeNode n) =>
                n.Game?.GameId == gameId ? n : n.Children.Select(Find).FirstOrDefault(x => x != null);
            return library.DisplayNodes.Select(Find).First(x => x != null)!;
        }
    }
}
