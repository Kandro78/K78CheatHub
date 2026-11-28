using System;
using System.Collections.Concurrent;
using System.IO;
using System.IO.Pipes;
using System.Threading;
using Trainer.Core;
using TrainerModule;
using Xunit;

public class PipeServerTests
{
    [Fact]
    public void Client_ConnectSendDisconnect_ReachesInbox_AndRepliesArrive()
    {
        var name = "TrainerApp-test-" + Guid.NewGuid().ToString("N");
        var inbox = new BlockingCollection<Message>();
        var server = new PipeServer(name, inbox.Add);
        server.Start();

        using (var client = new NamedPipeClientStream(".", name, PipeDirection.InOut))
        {
            client.Connect(5000);
            Assert.True(inbox.TryTake(out var first, 5000));
            Assert.Equal("connected", first.Type);

            var w = new StreamWriter(client) { AutoFlush = true };
            w.WriteLine(Protocol.Encode(new Message { Type = "set", CheatId = "god", Value = 1 }));
            Assert.True(inbox.TryTake(out var set, 5000));
            Assert.Equal(("set", "god", 1.0), (set.Type, set.CheatId, set.Value));

            server.Send(new Message { Type = "state" });
            var r = new StreamReader(client);
            Assert.Equal("state", Protocol.Decode(r.ReadLine()!).Type);
        }

        Assert.True(inbox.TryTake(out var last, 5000));
        Assert.Equal("disconnected", last.Type);

        // Accepts a new client after the first one left.
        using (var again = new NamedPipeClientStream(".", name, PipeDirection.InOut))
        {
            again.Connect(5000);
            Assert.True(inbox.TryTake(out var second, 5000));
            Assert.Equal("connected", second.Type);
        }
    }

    [Fact]
    public void Send_WithoutClient_DoesNotThrow()
    {
        var server = new PipeServer("TrainerApp-test-" + Guid.NewGuid().ToString("N"), _ => { });
        server.Send(new Message { Type = "state" });
    }
}
