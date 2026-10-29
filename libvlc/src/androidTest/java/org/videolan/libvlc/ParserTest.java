package org.videolan.libvlc;

import static org.junit.Assert.*;

import android.net.Uri;
import android.os.ParcelFileDescriptor;

import androidx.annotation.NonNull;
import androidx.test.ext.junit.runners.AndroidJUnit4;

import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.videolan.libvlc.interfaces.IMedia;

import java.io.IOException;
import java.util.concurrent.BlockingQueue;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;

@RunWith(AndroidJUnit4.class)
public class ParserTest {
    private static final long TIMEOUT_S = 30;

    private LibVLCTest.Context mContext;
    private final BlockingQueue<Integer> mQueue = new LinkedBlockingQueue<>();
    private final Parser.ParseListener mListener = new Parser.ParseListener() {
        @Override
        public void onParsed(@NonNull Parser.Task task, int status) {
            mQueue.add(status);
        }
    };

    @Before
    public void setUp() {
        mContext = new LibVLCTest.Context();
    }

    @After
    public void tearDown() {
        mContext.release();
    }

    private Media run(String url, long timeout, int flags, int expectedStatus)
            throws InterruptedException {
        final Media media = new Media(Uri.parse(url));
        parse(media, timeout, flags, expectedStatus);
        return media;
    }

    private void parse(Media media, long timeout, int flags, int expectedStatus)
            throws InterruptedException {
        final Parser.Config config = new Parser.Config();
        config.timeout = timeout;
        final Parser parser = new Parser(mContext.mLibVLC, config);
        assertTrue(mQueue.isEmpty());
        final Parser.Task task = parser.parse(new Parser.ParseRequest(media).setFlags(flags),
                                              mListener);
        assertNotNull(task);
        final Integer status = mQueue.poll(TIMEOUT_S, TimeUnit.SECONDS);
        assertNotNull("timeout", status);
        assertEquals(expectedStatus, (int) status);
        parser.release();
    }

    @Test
    public void runDone() throws InterruptedException {
        final Media media = run("mock://length=12345000;video_track_count=9;audio_track_count=3;" +
                                "video_width=100;video_height=50;audio_channels=3;audio_rate=48000;",
                                0, Parser.Flags.Parse, Parser.Status.Done);

        assertEquals(12345000, media.getDuration());

        IMedia.Track[] tracks;

        tracks = media.getTracks(IMedia.Track.Type.Video);
        assertNotNull(tracks);
        assertEquals(9, tracks.length);
        for (IMedia.Track track : tracks) {
            final IMedia.VideoTrack videoTrack = (IMedia.VideoTrack) track;
            assertEquals(100, videoTrack.width);
            assertEquals(50, videoTrack.height);
        }

        tracks = media.getTracks(IMedia.Track.Type.Audio);
        assertNotNull(tracks);
        assertEquals(3, tracks.length);
        for (IMedia.Track track : tracks) {
            final IMedia.AudioTrack audioTrack = (IMedia.AudioTrack) track;
            assertEquals(3, audioTrack.channels);
            assertEquals(48000, audioTrack.rate);
        }
        media.release();
    }

    @Test
    public void runFailed() throws InterruptedException {
        run("failed://", 0, Parser.Flags.Parse, Parser.Status.Failed).release();
    }

    @Test
    public void runTimeout() throws InterruptedException, IOException {
        /* Create a pipe to simulate a blocking input */
        final ParcelFileDescriptor[] fds = ParcelFileDescriptor.createPipe();

        run("fd://" + fds[0].getFd(), 200000, Parser.Flags.Parse, Parser.Status.Timeout).release();

        fds[0].close();
        fds[1].close();
    }

    /* Parse the media and return its sub items, retained, checking that they
       are the same objects within the same parsing */
    private IMedia[] parseSubItems(Media media, int nodeCount) throws InterruptedException {
        parse(media, 0, Parser.Flags.Parse, Parser.Status.Done);

        final IMedia[] mediaArray = media.subItems();
        assertEquals(nodeCount, mediaArray.length);
        final IMedia[] sameMediaArray = media.subItems();
        for (int i = 0; i < nodeCount; ++i) {
            assertNotNull(mediaArray[i]);
            assertSame(mediaArray[i], sameMediaArray[i]);
            assertEquals("submock[" + i + "]", mediaArray[i].getMeta(IMedia.Meta.Title));
        }
        for (IMedia submedia : sameMediaArray)
            submedia.release();
        return mediaArray;
    }

    @Test
    public void runSubItems() throws InterruptedException {
        final int nodeCount = 99;
        final Media media = new Media(Uri.parse("mock://node_count=" + nodeCount));

        /* Parsing the same media again replaces its sub items */
        final IMedia[] first = parseSubItems(media, nodeCount);
        final IMedia[] second = parseSubItems(media, nodeCount);
        for (int i = 0; i < nodeCount; ++i)
            assertNotSame(first[i], second[i]);

        for (IMedia submedia : first)
            submedia.release();
        for (IMedia submedia : second)
            submedia.release();
        media.release();
    }
}
