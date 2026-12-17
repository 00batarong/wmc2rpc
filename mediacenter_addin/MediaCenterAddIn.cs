using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Pipes;
using System.Text;
using System.Threading;
using Microsoft.MediaCenter;
using Microsoft.MediaCenter.Hosting;

namespace Wmc2Rpc.MediaCenterAddIn
{
    public sealed class Wmc2RpcAddIn : IAddInEntryPoint, IAddInModule
    {
        private const string PipeName = "wmc2rpc-mediacenter";
        private static readonly TimeSpan RecentMetadataWindow = TimeSpan.FromSeconds(15);
        private static string lastTitle = string.Empty;
        private static string lastArtist = string.Empty;
        private static DateTime lastMetadataRead = DateTime.MinValue;

        public void Initialize(Dictionary<string, object> appInfo, Dictionary<string, object> entryPointInfo)
        {
        }

        public void Uninitialize()
        {
        }

        public void Launch(AddInHost host)
        {
            if (string.Equals(Environment.GetEnvironmentVariable("WMC2RPC_DISABLE_ADDIN"), "1",
                              StringComparison.Ordinal))
            {
                return;
            }

            while (true)
            {
                try
                {
                    using (NamedPipeServerStream pipe = new NamedPipeServerStream(
                               PipeName, PipeDirection.Out, 1, PipeTransmissionMode.Byte, PipeOptions.None))
                    {
                        pipe.WaitForConnection();
                        using (StreamWriter writer = new StreamWriter(pipe, new UTF8Encoding(false)))
                        {
                            while (pipe.IsConnected)
                            {
                                writer.WriteLine(CreateSnapshot(host));
                                writer.Flush();
                                Thread.Sleep(1000);
                            }
                        }
                    }
                }
                catch (Exception)
                {
                    Thread.Sleep(1000);
                }
            }
        }

        private static string CreateSnapshot(AddInHost host)
        {
            MediaExperience experience;
            try
            {
                MediaCenterEnvironment environment = host.MediaCenterEnvironment;
                experience = environment == null ? null : environment.MediaExperience;
            }
            catch (Exception)
            {
                return "none\tvideo\t\t\t\t";
            }
            if (experience == null)
            {
                return "none\tvideo\t\t\t\t";
            }

            MediaTransport transport = null;
            try
            {
                transport = experience.Transport;
            }
            catch (Exception)
            {
            }

            string status = "idle";
            try
            {
                status = GetStatus(transport == null ? "Undefined" : transport.PlayState.ToString());
            }
            catch (Exception)
            {
            }

            MediaMetadata metadata = null;
            try
            {
                metadata = experience.MediaMetadata;
            }
            catch (Exception)
            {
            }

            string title = string.Empty;
            string artist = string.Empty;
            string mediaType = string.Empty;
            long? elapsed = null;
            long? duration = null;
            try
            {
                title = MediaMetadataReader.ReadTitle(metadata);
                artist = MediaMetadataReader.ReadArtist(metadata);
                duration = MediaMetadataReader.ReadDuration(metadata);
            }
            catch (Exception)
            {
            }
            try
            {
                mediaType = experience.MediaType.ToString();
            }
            catch (Exception)
            {
            }
            try
            {
                elapsed = transport == null ? (long?)null : MediaMetadataReader.GetTimeSeconds(transport.Position);
            }
            catch (Exception)
            {
            }

            if (!string.IsNullOrEmpty(title))
            {
                if (!string.Equals(title, lastTitle, StringComparison.Ordinal))
                {
                    lastArtist = artist;
                }
                else if (!string.IsNullOrEmpty(artist))
                {
                    lastArtist = artist;
                }
                lastTitle = title;
                lastMetadataRead = DateTime.UtcNow;
            }
            if (string.Equals(status, "stopped", StringComparison.Ordinal))
            {
                lastTitle = string.Empty;
                lastArtist = string.Empty;
                lastMetadataRead = DateTime.MinValue;
            }
            bool metadataIsRecent = lastMetadataRead != DateTime.MinValue &&
                                    DateTime.UtcNow - lastMetadataRead <= RecentMetadataWindow;
            title = MediaMetadataReader.RetainRecentValue(
                title, lastTitle, !string.Equals(status, "stopped", StringComparison.Ordinal), metadataIsRecent);
            artist = MediaMetadataReader.RetainRecentValue(
                artist, lastArtist, !string.Equals(status, "stopped", StringComparison.Ordinal), metadataIsRecent);

            string kind = !string.IsNullOrEmpty(artist) || MediaMetadataReader.IsAudioType(mediaType)
                ? "audio"
                : "video";
            return status + "\t" + kind + "\t" + FormatSeconds(elapsed) + "\t" +
                   FormatSeconds(duration) + "\t" + CleanField(title) + "\t" + CleanField(artist);
        }

        private static string GetStatus(string playState)
        {
            if (string.Equals(playState, "Playing", StringComparison.OrdinalIgnoreCase) ||
                string.Equals(playState, "Buffering", StringComparison.OrdinalIgnoreCase))
            {
                return "playing";
            }
            if (string.Equals(playState, "Paused", StringComparison.OrdinalIgnoreCase))
            {
                return "paused";
            }
            if (string.Equals(playState, "Stopped", StringComparison.OrdinalIgnoreCase) ||
                string.Equals(playState, "Finished", StringComparison.OrdinalIgnoreCase))
            {
                return "stopped";
            }
            return "idle";
        }

        private static string FormatSeconds(long? seconds)
        {
            return seconds.HasValue ? seconds.Value.ToString(CultureInfo.InvariantCulture) : string.Empty;
        }

        private static string CleanField(string value)
        {
            if (string.IsNullOrEmpty(value))
            {
                return string.Empty;
            }
            return value.Replace('\t', ' ').Replace('\r', ' ').Replace('\n', ' ');
        }
    }
}