#include "TimeStretcher.h"

#include <algorithm>
#include <cmath>

void TimeStretcher::configure(int sampleRate)
{
    m_piece = sampleRate * 30 / 1000;
    m_overlap = sampleRate * 8 / 1000;
    m_search = sampleRate * 10 / 1000;
    reset();
}

void TimeStretcher::reset()
{
    m_input.clear();
    m_tail.clear();
    m_skip = 0;
    m_pendingSkip = 0;
}

// Where, near the start of the input, does the sound look most like the tail
// of the last piece? Joining there avoids clicks and wobbling
size_t TimeStretcher::bestOffset() const
{
    size_t best = 0;
    double bestScore = -1e300;
    for (size_t offset = 0; offset < m_search; ++offset) {
        double match = 0;
        double energy = 1;   // never divide by zero
        for (size_t i = 0; i < m_overlap; ++i) {
            const int a = m_tail[2 * i] + m_tail[2 * i + 1];   // left + right
            const int b = m_input[2 * (offset + i)] + m_input[2 * (offset + i) + 1];
            match += static_cast<double>(a) * b;
            energy += static_cast<double>(b) * b;
        }
        const double score = match / std::sqrt(energy);
        if (score > bestScore) {
            bestScore = score;
            best = offset;
        }
    }
    return best;
}

void TimeStretcher::process(const int16_t *data, size_t frames, double speed, QByteArray &out)
{
    // First drop what the last piece wanted to skip but had not arrived
    const size_t dropped = std::min(m_pendingSkip, frames);
    m_pendingSkip -= dropped;
    m_input.insert(m_input.end(), data + 2 * dropped, data + 2 * frames);

    const size_t step = m_piece - m_overlap;   // frames produced by each piece
    while (m_input.size() / 2 >= m_search + m_piece) {
        const size_t start = m_tail.empty() ? 0 : bestOffset();
        const int16_t *piece = m_input.data() + 2 * start;

        // The beginning of this piece fades in while the last tail fades out
        std::vector<int16_t> result(piece, piece + 2 * step);
        for (size_t i = 0; i < m_tail.size() / 2; ++i) {
            const double in = static_cast<double>(i) / m_overlap;
            for (int channel = 0; channel < 2; ++channel) {
                const size_t s = 2 * i + channel;
                result[s] = static_cast<int16_t>(m_tail[s] * (1 - in) + piece[s] * in);
            }
        }
        out.append(reinterpret_cast<const char *>(result.data()),
                   result.size() * sizeof(int16_t));
        m_tail.assign(piece + 2 * step, piece + 2 * m_piece);

        // Move forward "speed" times more than what we produced
        m_skip += step * speed;
        const size_t skip = static_cast<size_t>(m_skip);
        m_skip -= skip;
        const size_t now = std::min(skip, m_input.size() / 2);
        m_input.erase(m_input.begin(), m_input.begin() + 2 * now);
        m_pendingSkip = skip - now;
    }
}
