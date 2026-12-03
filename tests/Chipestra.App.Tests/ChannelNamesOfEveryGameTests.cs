// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using Chipestra.App.ViewModels;
using Chipestra.Core;
using Xunit;

namespace Chipestra.App.Tests
{
    public class ChannelNamesOfEveryGameTests
    {
        private static string? XmlFolder()
        {
            var dir = new DirectoryInfo(AppContext.BaseDirectory);
            for (; dir != null; dir = dir.Parent)
            {
                string candidate = Path.Combine(dir.FullName, "xml");
                if (Directory.Exists(candidate) && File.Exists(Path.Combine(dir.FullName, "Chipestra.slnx")))
                {
                    return candidate;
                }
            }
            return null;
        }

        // Loads every game of the repository's xml folder whose ROMs are under CHIPESTRA_ROM_ROOT (the test does
        // nothing without it) and checks that every channel name its Machine registers has a rule in the formatter.
        [Fact]
        public void EveryChannelOfEveryLoadableGame_HasAFormatterRule()
        {
            string? romRoot = Environment.GetEnvironmentVariable("CHIPESTRA_ROM_ROOT");
            string? xml = XmlFolder();
            if (string.IsNullOrEmpty(romRoot) || xml == null)
            {
                return;
            }

            GameDefinitionLoadResult loaded = GameDefinitionCatalog.LoadDirectory(xml);
            var unknown = new List<string>();
            int loadedGames = 0;
            foreach (KeyValuePair<string, GameDefinition> entry in loaded.Catalog.OrderBy(e => e.Key, StringComparer.Ordinal))
            {
                using var player = new Player(new Dictionary<string, GameDefinition> { { entry.Key, entry.Value } });
                if (player.LoadGame(entry.Key, romRoot) != ChipestraResult.Ok)
                {
                    continue;
                }
                ++loadedGames;
                int count = player.Status.ChannelCount ?? 0;
                var names = new List<(string DeviceName, string ChannelName)>();
                for (int i = 0; i < count; i++)
                {
                    ChipestraLogicalChannelInfo? info = player.GetChannelInfo(i);
                    if (info == null)
                    {
                        continue;
                    }
                    names.Add((info.Value.DeviceName, info.Value.ChannelName));
                    if (!ChannelDisplayNameFormatter.IsRecognized(info.Value.DeviceName, info.Value.ChannelName))
                    {
                        unknown.Add($"{entry.Key}: '{info.Value.DeviceName}' / '{info.Value.ChannelName}'");
                    }
                }
                // As the channel strips do: in a Debug build a name without a rule trips an assertion here.
                ChannelDisplayNameFormatter.Format(names);
            }

            Assert.True(loadedGames > 0, "no game could be loaded from CHIPESTRA_ROM_ROOT");
            Assert.True(unknown.Count == 0, "names without a formatter rule:\n" + string.Join("\n", unknown.Distinct()));
        }
    }
}
