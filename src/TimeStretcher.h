#pragma once

#include <QByteArray>

#include <cstdint>
#include <vector>

// Makes 16-bit stereo sound shorter without changing its pitch.
// It cuts the sound into short pieces, skips part of it between one piece
// and the next, and fades each piece into the following one (WSOLA)
class TimeStretcher
{
public:
    void configure(int sampleRate);   // sizes of the pieces for this rate
    void reset();                     // forgets the sound kept from before

    // Adds "frames" stereo frames and appends the finished sound to "out".
    // "speed" is how many times shorter the result is (1 or more)
    void process(const int16_t *data, size_t frames, double speed, QByteArray &out);

private:
    size_t bestOffset() const;

    size_t m_piece = 1440;    // frames in each piece (30 ms at 48 kHz)
    size_t m_overlap = 384;   // frames faded between two pieces (8 ms)
    size_t m_search = 480;    // how far we look for the best join (10 ms)
    std::vector<int16_t> m_input;   // sound waiting to be used
    std::vector<int16_t> m_tail;    // end of the last piece, to fade out
    double m_skip = 0;              // fraction of a frame still to skip
    size_t m_pendingSkip = 0;       // frames to skip that have not arrived yet
};
