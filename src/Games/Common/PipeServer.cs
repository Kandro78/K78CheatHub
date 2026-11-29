using System;
using System.IO;
using System.IO.Pipes;
using System.Text;
using System.Threading;
using Trainer.Core;

namespace TrainerModule
{
    // One client at a time; accepts again after a disconnect. Reports "connected" and
    // "disconnected" as messages so the host handles them on the game thread.
    public class PipeServer
    {
        readonly string name;
        readonly Action<Message> received;
        readonly object writeLock = new object();
        StreamWriter? writer;

        public PipeServer(string name, Action<Message> received) { this.name = name; this.received = received; }

        public void Start() => new Thread(Loop) { IsBackground = true, Name = "TrainerApp pipe" }.Start();

        // Only the user running the game may connect, never over the network (the default pipe DACL lets Everyone and
        // anonymous read, so another account could take the one instance). .NET 6+: CurrentUserOnly, remote clients
        // are refused by default; .NET Framework: an explicit DACL.
        NamedPipeServerStream Create()
        {
            // Asynchronous = overlapped handle, so Send isn't serialized behind the pending ReadLine.
            // Buffers: with size 0 every write waits for the app to read, which would stall game frames.
#if NETFRAMEWORK
            // Unity's Mono (GK2, Magicraft) can't create a pipe with a PipeSecurity: every attempt threw and the module
            // never opened its pipe (1.0.2, found 2026-11-29). There the default security stays, as before 1.0.2.
            if (Type.GetType("Mono.Runtime") != null)
                return new NamedPipeServerStream(name, PipeDirection.InOut, 1, PipeTransmissionMode.Byte, PipeOptions.Asynchronous, 65536, 65536);
            var security = new System.IO.Pipes.PipeSecurity();
            var user = System.Security.Principal.WindowsIdentity.GetCurrent().User!;
            security.AddAccessRule(new PipeAccessRule(user, PipeAccessRights.FullControl, System.Security.AccessControl.AccessControlType.Allow));
            security.AddAccessRule(new PipeAccessRule(new System.Security.Principal.SecurityIdentifier(System.Security.Principal.WellKnownSidType.NetworkSid, null),
                PipeAccessRights.FullControl, System.Security.AccessControl.AccessControlType.Deny));
            return new NamedPipeServerStream(name, PipeDirection.InOut, 1, PipeTransmissionMode.Byte, PipeOptions.Asynchronous, 65536, 65536, security);
#else
            return new NamedPipeServerStream(name, PipeDirection.InOut, 1, PipeTransmissionMode.Byte, PipeOptions.Asynchronous | PipeOptions.CurrentUserOnly, 65536, 65536);
#endif
        }

        void Loop()
        {
            while (true)
            {
                bool wasConnected = false;
                try
                {
                    using var pipe = Create();
                    pipe.WaitForConnection();
                    wasConnected = true;
                    var utf8 = new UTF8Encoding(false);
                    lock (writeLock) writer = new StreamWriter(pipe, utf8) { AutoFlush = true };
                    received(new Message { Type = "connected" });
                    var reader = new StreamReader(pipe, utf8);
                    string? line;
                    while ((line = reader.ReadLine()) != null)
                    {
                        try { received(Protocol.Decode(line)); }
                        catch (FormatException) { Send(new Message { Type = "error", Text = "bad message" }); }
                    }
                }
                catch (IOException) { }
                catch (ObjectDisposedException) { }
                catch (Exception) { } // e.g. UnauthorizedAccessException when another process holds the name: retry below, never kill the thread
                lock (writeLock) writer = null;
                if (wasConnected) received(new Message { Type = "disconnected" });
                else Thread.Sleep(1000); // creating or waiting failed before a client came: retry slowly, not in a tight loop
            }
        }

        public void Send(Message m)
        {
            lock (writeLock)
            {
                if (writer == null) return;
                try { writer.WriteLine(Protocol.Encode(m)); }
                catch (IOException) { writer = null; }
                catch (ObjectDisposedException) { writer = null; }
            }
        }
    }
}
