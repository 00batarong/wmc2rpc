using System;
using System.Collections;
using System.Globalization;

namespace Wmc2Rpc.MediaCenterAddIn
{
    internal static class MediaMetadataReader
    {
        internal static string ReadTitle(IDictionary metadata)
        {
            return ReadString(metadata, "TrackTitle", "Title", "MediaTitle", "ProgramTitle", "Name");
        }

        internal static string ReadArtist(IDictionary metadata)
        {
            return ReadString(metadata, "TrackArtist", "Artist", "AlbumArtist", "Author", "Performer");
        }

        internal static long? ReadDuration(IDictionary metadata)
        {
            return GetTimeSeconds(ReadValue(metadata, "TrackDuration", "Duration", "MediaDuration", "Length", "TotalTime"));
        }

        internal static bool IsAudioType(string mediaType)
        {
            return string.Equals(mediaType, "Audio", StringComparison.OrdinalIgnoreCase) ||
                   string.Equals(mediaType, "Radio", StringComparison.OrdinalIgnoreCase);
        }

        internal static string RetainRecentValue(string value, string previousValue,
                                                  bool playbackNotStopped, bool previousValueIsRecent)
        {
            if (!string.IsNullOrEmpty(value))
            {
                return value;
            }
            return playbackNotStopped && previousValueIsRecent ? previousValue : string.Empty;
        }

        private static string ReadString(IDictionary metadata, params string[] names)
        {
            foreach (string name in names)
            {
                object value = ReadValue(metadata, name);
                if (value == null)
                {
                    continue;
                }

                string text = Convert.ToString(value, CultureInfo.InvariantCulture);
                if (!string.IsNullOrEmpty(text.Trim()))
                {
                    return text;
                }
            }
            return string.Empty;
        }

        private static object ReadValue(IDictionary metadata, params string[] names)
        {
            if (metadata == null)
            {
                return null;
            }

            foreach (string name in names)
            {
                foreach (DictionaryEntry entry in metadata)
                {
                    string key = Convert.ToString(entry.Key, CultureInfo.InvariantCulture);
                    if (string.Equals(key, name, StringComparison.OrdinalIgnoreCase))
                    {
                        return entry.Value;
                    }
                }
            }
            return null;
        }

        internal static long? GetTimeSeconds(object value)
        {
            if (value is TimeSpan)
            {
                TimeSpan time = (TimeSpan)value;
                return time.TotalSeconds < 0 ? (long?)null : (long?)time.TotalSeconds;
            }
            if (value == null)
            {
                return null;
            }

            string text = Convert.ToString(value, CultureInfo.InvariantCulture);
            if (text.IndexOf(':') >= 0)
            {
                TimeSpan parsed;
                if (TimeSpan.TryParse(text, CultureInfo.InvariantCulture, out parsed) && parsed.TotalSeconds >= 0)
                {
                    return (long)parsed.TotalSeconds;
                }
                return null;
            }

            decimal seconds;
            if (decimal.TryParse(text, NumberStyles.Number, CultureInfo.InvariantCulture, out seconds) && seconds >= 0)
            {
                return (long)decimal.Truncate(seconds);
            }
            return null;
        }
    }
}