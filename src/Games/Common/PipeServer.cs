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

        void Loop()
        {
            while (true)
            {
                try
                {
                    // Asynchronous = overlapped handle, so Send isn't serialized behind the pending ReadLine.
                    // Buffers: with size 0 every write waits for the app to read, which would stall game frames.
                    using var pipe = new NamedPipeServerStream(name, PipeDirection.InOut, 1, PipeTransmissionMode.Byte, PipeOptions.Asynchronous, 65536, 65536);
                    pipe.WaitForConnection();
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
                lock (writeLock) writer = null;
                received(new Message { Type = "disconnected" });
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
