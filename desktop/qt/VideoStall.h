#pragma once

#include <QtGlobal>

// Measure missing video in media time. Repeated polls while the audio clock
// is stopped must never count towards a retry.
class VideoStall
{
public:
    bool observe(qint64 positionUs, qint64 frameEndUs, bool audioPlaying,
                 bool videoDone, int queuedFrames, bool delivered)
    {
        if (!audioPlaying || videoDone || queuedFrames || delivered || frameEndUs <= 0
            || positionUs <= frameEndUs) {
            m_since = -1;
            return false;
        }
        if (m_since < 0 || positionUs < m_since)
            m_since = positionUs;
        return positionUs - m_since >= 3000000;
    }

private:
    qint64 m_since = -1;
};
