// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
// The register behaviour follows MAME's i8251 (src/devices/machine/i8251.cpp, mame0289; license: BSD-3-Clause,
// copyright-holders: smf); see THIRD-PARTY-NOTICES.md.
#pragma once

#include <cstdint>

// The part of the 8251 (uPD71051) serial interface that the Sega digital sound boards use: they receive the bytes of the main board and
// read the chip's status. The bit timing of the line is not modelled: the caller hands in each byte at the moment it has been received.
class I8251Uart {
public:
    static constexpr std::uint8_t kStatusTxReady = 0x01;
    static constexpr std::uint8_t kStatusRxReady = 0x02;
    static constexpr std::uint8_t kStatusTxEmpty = 0x04;
    static constexpr std::uint8_t kStatusParityError = 0x08;
    static constexpr std::uint8_t kStatusOverrun = 0x10;
    static constexpr std::uint8_t kStatusFramingError = 0x20;

    I8251Uart() { Reset(); }

    void Reset() {
        next_ = Next::Mode;
        status_ = kStatusTxEmpty | kStatusTxReady;
        mode_ = 0;
        command_ = 0;
        rx_data_ = 0;
        sync_count_ = 0;
    }

    // The control port (offset 1): the mode byte first, then the sync characters of a synchronous mode, then commands.
    void ControlWrite(std::uint8_t data) {
        switch (next_) {
            case Next::Mode:
                mode_ = data;
                if ((mode_ & 3) == 0) {
                    sync_count_ = (mode_ & 0x80) ? 1 : 2;
                    next_ = Next::Sync;
                } else {
                    next_ = Next::Command;
                }
                break;
            case Next::Sync:
                if (--sync_count_ <= 0) next_ = Next::Command;
                break;
            case Next::Command:
                command_ = data;
                if (data & 0x10) status_ &= static_cast<std::uint8_t>(~(kStatusParityError | kStatusOverrun | kStatusFramingError));
                if (data & 0x40) next_ = Next::Mode;
                break;
        }
    }

    std::uint8_t StatusRead() const { return status_; }

    // The data port (offset 0): reading takes the received byte and clears RxRDY.
    std::uint8_t DataRead() {
        status_ &= static_cast<std::uint8_t>(~kStatusRxReady);
        return rx_data_;
    }
    // A byte written for transmission: the boards do not use the transmitter's output.
    void DataWrite(std::uint8_t) {}

    // A complete byte arrived on RXD. It is taken only when the receiver is enabled (bit 2 of the command).
    void Receive(std::uint8_t value) {
        if ((command_ & 0x04) == 0) return;
        if (status_ & kStatusRxReady) status_ |= kStatusOverrun;
        rx_data_ = value;
        status_ |= kStatusRxReady;
    }

    // The RxRDY pin: high while a received byte waits and the receiver is enabled.
    bool RxReadyPin() const { return (command_ & 0x04) != 0 && (status_ & kStatusRxReady) != 0; }

private:
    enum class Next { Mode, Sync, Command };
    Next next_ = Next::Mode;
    std::uint8_t status_ = 0;
    std::uint8_t mode_ = 0;
    std::uint8_t command_ = 0;
    std::uint8_t rx_data_ = 0;
    int sync_count_ = 0;
};
