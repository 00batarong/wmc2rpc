using System;
using System.Collections;
using Wmc2Rpc.MediaCenterAddIn;

internal static class MediaCenterAddInMetadataTests
{
    private static int Main()
    {
        IDictionary metadata = new Hashtable();
        metadata["Title"] = "Windows Media Center";
        metadata["TrackTitle"] = "What I Need";
        metadata["TrackArtist"] = "Paper Skies";
        metadata["TrackDuration"] = 240;

        if (MediaMetadataReader.ReadTitle(metadata) != "What I Need" ||
            MediaMetadataReader.ReadArtist(metadata) != "Paper Skies" ||
            MediaMetadataReader.ReadDuration(metadata) != 240 ||
            !MediaMetadataReader.IsAudioType("Audio") ||
            !MediaMetadataReader.IsAudioType("Radio") ||
            MediaMetadataReader.IsAudioType("Video"))
        {
            Console.Error.WriteLine("Media Center music metadata mapping failed.");
            return 1;
        }

        Console.WriteLine("Media Center add-in metadata tests passed.");
        return 0;
    }
}