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
            try
            {
                MediaCenterEnvironment environment = host.MediaCenterEnvironment;
                MediaExperience experience = environment == null ? null : environment.MediaExperience;
                if (experience == null)
                {
                    return "none\tvideo\t\t\t\t";
                }

                MediaTransport transport = experience.Transport;
                string status = GetStatus(transport == null ? "Undefined" : transport.PlayState.ToString());
                MediaMetadata metadata = experience.MediaMetadata;
                string title = MediaMetadataReader.ReadTitle(metadata);
                string artist = MediaMetadataReader.ReadArtist(metadata);
                string kind = !string.IsNullOrEmpty(artist) ||
                              MediaMetadataReader.IsAudioType(experience.MediaType.ToString())
                    ? "audio"
                    : "video";
                long? elapsed = transport == null
                    ? (long?)null
                    : MediaMetadataReader.GetTimeSeconds(transport.Position);
                long? duration = MediaMetadataReader.ReadDuration(metadata);

                return status + "\t" + kind + "\t" + FormatSeconds(elapsed) + "\t" +
                       FormatSeconds(duration) + "\t" + CleanField(title) + "\t" + CleanField(artist);
            }
            catch (Exception)
            {
                return "none\tvideo\t\t\t\t";
            }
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