// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using Chipestra.Core;
using Xunit;

namespace Chipestra.Core.Tests
{
    public class PlaybackFaultTests
    {
        [Fact]
        public void GetPlaybackFault_BeforePlayback_IsAnEmptyRecord()
        {
            using var session = new NativeRuntimeSession();
            Assert.Equal(ChipestraResult.Ok, session.LoadMachine("TEST_MACHINE", "STANDARD"));

            Assert.Equal(ChipestraResult.Ok, session.GetPlaybackFault(out PlaybackFault fault));
            Assert.False(fault.Faulted);
            Assert.Equal(0UL, fault.ExceptionCount);
            Assert.Equal("", fault.LastMessage);
        }

        [Fact]
        public void GetPlaybackFault_WithoutAMachine_IsInvalidState()
        {
            using var session = new NativeRuntimeSession();

            Assert.Equal(ChipestraResult.InvalidState, session.GetPlaybackFault(out _));
        }

        [Fact]
        public void GetPlaybackFault_WhilePlayingAHealthyMachine_ReportsNoFault()
        {
            using var session = new NativeRuntimeSession();
            Assert.Equal(ChipestraResult.Ok, session.LoadMachine("TEST_MACHINE", "STANDARD"));
            Assert.Equal(ChipestraResult.Ok, session.SelectNullOutput());
            Assert.Equal(ChipestraResult.Ok, session.StartAudio());
            Assert.Equal(ChipestraResult.Ok, session.StartPlayback());
            System.Threading.Thread.Sleep(100);

            Assert.Equal(ChipestraResult.Ok, session.GetPlaybackFault(out PlaybackFault fault));
            Assert.False(fault.Faulted);
            Assert.Equal(0UL, fault.ExceptionCount);

            session.StopPlayback();
            session.StopAudio();
        }
    }
}
