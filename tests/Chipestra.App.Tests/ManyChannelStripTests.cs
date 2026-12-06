// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System;
using System.Collections.Generic;
using System.Collections.Specialized;
using System.Diagnostics;
using System.Threading;
using Chipestra.App.ViewModels;
using Chipestra.Core;
using Xunit;
using Xunit.Abstractions;

namespace Chipestra.App.Tests
{
    // The Channel Meter with far more channels than any board has today (66 and 130), on TEST_MACHINE's many-channel
    // variants (no ROM, no audio device), plus the pure math behind the sideways scrolling.
    public class ManyChannelStripTests
    {
        private readonly ITestOutputHelper _output;

        public ManyChannelStripTests(ITestOutputHelper output)
        {
            _output = output;
        }

        private static IReadOnlyDictionary<string, GameDefinition> Catalog(string variant, string gameId = "MANY")
        {
            var game = new GameDefinition
            {
                GameId = gameId,
                Title = "Many channels " + variant,
                MachineId = "TEST_MACHINE",
                VariantId = variant,
                RequiredResources = Array.Empty<RomResource>(),
                Tracks = new List<TrackDefinition>
                {
                    new TrackDefinition { Id = "T1", DisplayName = "Track 1", Command = 1 },
                    new TrackDefinition { Id = "T2", DisplayName = "Track 2", Command = 2 },
                },
            };
            return new Dictionary<string, GameDefinition>(StringComparer.Ordinal) { { gameId, game } };
        }

        private static Player StartPlaying(string variant)
        {
            var player = new Player(Catalog(variant));
            Assert.Equal(ChipestraResult.Ok, player.LoadGame("MANY"));
            Assert.Equal(ChipestraResult.Ok, player.SelectOutput(OutputKind.Null));
            Assert.Equal(ChipestraResult.Ok, player.SelectTrack("T1"));
            for (int waited = 0; waited < 2000; waited += 5)
            {
                if ((player.Status.RenderCounters?.SubmittedFrameCount ?? 0) >= 1)
                {
                    return player;
                }
                Thread.Sleep(5);
            }
            player.Dispose();
            throw new Xunit.Sdk.XunitException("no frames were rendered");
        }

        [Theory]
        [InlineData("CH66", 66)]
        [InlineData("CH130", 130)]
        public void Rebind_ListsEveryChannelOfTheMachine(string variant, int count)
        {
            using Player player = StartPlaying(variant);
            var mixer = new ChannelMixerViewModel();
            mixer.Rebind(player);

            // The strip row always has at least 68 slots; the slots beyond the Machine's channels are inactive.
            Assert.Equal(Math.Max(68, count), mixer.Channels.Count);
            Assert.All(mixer.Channels.Take(count), c => Assert.True(c.IsActive));
            Assert.Equal(count - 1, mixer.Channels[count - 1].Index);
            player.Stop();
        }

        [Theory]
        [InlineData("CH66")]
        [InlineData("CH130")]
        public void RefreshMeters_UpdatesEveryChannelAndStaysWithinThePollBudget(string variant)
        {
            using Player player = StartPlaying(variant);
            var mixer = new ChannelMixerViewModel();
            mixer.Rebind(player);
            mixer.RefreshMeters();

            Assert.All(mixer.Channels.Where(c => c.IsActive), c => Assert.True(c.Peak > 0.0f));

            // The poll tick runs every 33 ms; one refresh must be far below that. This bound is deliberately loose
            // (it only catches an order-of-magnitude regression); the measured value is written to the test output.
            const int iterations = 200;
            var watch = Stopwatch.StartNew();
            for (int i = 0; i < iterations; i++)
            {
                mixer.RefreshMeters();
            }
            watch.Stop();
            double averageMs = watch.Elapsed.TotalMilliseconds / iterations;
            _output.WriteLine($"{variant}: RefreshMeters average {averageMs:F3} ms over {iterations} calls");
            Assert.True(averageMs < 10.0, $"RefreshMeters took {averageMs:F3} ms on average");
            player.Stop();
        }

        [Fact]
        public void Rebind_RaisesResetSoTheViewGoesBackToTheFirstChannel()
        {
            using Player first = StartPlaying("CH66");
            var mixer = new ChannelMixerViewModel();
            var actions = new List<NotifyCollectionChangedAction>();
            mixer.Channels.CollectionChanged += (_, e) => actions.Add(e.Action);

            mixer.Rebind(first);
            Assert.Contains(NotifyCollectionChangedAction.Reset, actions);
            first.Stop();
        }

        [Fact]
        public void SelectingAnotherTrackOfTheSameGameDoesNotTouchTheStripList()
        {
            using Player player = StartPlaying("CH130");
            var mixer = new ChannelMixerViewModel();
            mixer.Rebind(player);

            var actions = new List<NotifyCollectionChangedAction>();
            mixer.Channels.CollectionChanged += (_, e) => actions.Add(e.Action);
            Assert.Equal(ChipestraResult.Ok, player.SelectTrack("T2"));
            mixer.RefreshMeters();

            Assert.Empty(actions);
            Assert.Equal(130, mixer.Channels.Count);
            player.Stop();
        }

        // --- ChannelStripScrolling ---

        [Fact]
        public void NextOffset_OneNotchMovesThreeStrips()
        {
            Assert.Equal(81.0, ChannelStripScrolling.NextOffset(0, 120, towardEnd: true, extentWidth: 1848, viewportWidth: 1000));
            Assert.Equal(0.0, ChannelStripScrolling.NextOffset(81, 120, towardEnd: false, extentWidth: 1848, viewportWidth: 1000));
            Assert.Equal(162.0, ChannelStripScrolling.NextOffset(0, 240, towardEnd: true, extentWidth: 1848, viewportWidth: 1000));
        }

        [Fact]
        public void NextOffset_StaysInsideTheScrollableRange()
        {
            Assert.Equal(0.0, ChannelStripScrolling.NextOffset(10, 120, towardEnd: false, extentWidth: 1848, viewportWidth: 1000));
            Assert.Equal(848.0, ChannelStripScrolling.NextOffset(800, 120, towardEnd: true, extentWidth: 1848, viewportWidth: 1000));
            // Everything fits: there is nothing to scroll.
            Assert.Equal(0.0, ChannelStripScrolling.NextOffset(0, 120, towardEnd: true, extentWidth: 900, viewportWidth: 1000));
        }

        [Theory]
        [InlineData(0x00780000L, 120)]
        [InlineData(0xFF880000L, -120)]
        [InlineData(0x00000000L, 0)]
        public void TiltDeltaFromWParam_ReadsTheSignedHighWord(long wParam, int expected)
        {
            Assert.Equal(expected, ChannelStripScrolling.TiltDeltaFromWParam(wParam));
        }
    }
}
