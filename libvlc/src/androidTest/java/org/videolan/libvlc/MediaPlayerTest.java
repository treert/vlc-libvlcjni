package org.videolan.libvlc;

import static org.junit.Assert.*;

import android.net.Uri;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.test.ext.junit.runners.AndroidJUnit4;

import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.videolan.libvlc.interfaces.IMedia;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.concurrent.BlockingQueue;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;

@RunWith(AndroidJUnit4.class)
public class MediaPlayerTest {
    private static final long TIMEOUT_S = 30;

    private LibVLCTest.Context mContext;
    private MediaPlayer mMediaPlayer;
    private Listener mListener;

    private class Listener implements MediaPlayer.Listener {
        final BlockingQueue<IMedia> mediaChanged = new LinkedBlockingQueue<>();
        final BlockingQueue<IMedia> mediaParsed = new LinkedBlockingQueue<>();
        final BlockingQueue<List<Object>> trackList = new LinkedBlockingQueue<>();
        final BlockingQueue<List<Object>> trackSelection = new LinkedBlockingQueue<>();
        final BlockingQueue<List<Integer>> programList = new LinkedBlockingQueue<>();
        final BlockingQueue<List<Integer>> programSelection = new LinkedBlockingQueue<>();
        final BlockingQueue<Integer> titlesChanged = new LinkedBlockingQueue<>();
        final BlockingQueue<List<Object>> titleSelection = new LinkedBlockingQueue<>();
        final BlockingQueue<List<Object>> chapterSelection = new LinkedBlockingQueue<>();
        final BlockingQueue<IMedia> subItemsChanged = new LinkedBlockingQueue<>();

        final ArrayList<Media> nextMedias = new ArrayList<>();

        @Override
        public void onMediaChanged(@Nullable IMedia media) {
            if (media != null)
                mediaChanged.add(media);
        }

        @Override
        public void onStateChanged(int state) {
            if (state != MediaPlayer.State.Stopped)
                return;
            final Media next;
            synchronized (nextMedias) {
                next = nextMedias.isEmpty() ? null : nextMedias.remove(0);
            }
            if (next != null) {
                mMediaPlayer.setMedia(next);
                mMediaPlayer.play();
            }
        }

        @Override
        public void onTrackListChanged(int action, int type, @NonNull String id) {
            trackList.add(Arrays.asList(action, type, id));
        }

        @Override
        public void onTrackSelectionChanged(int type, @Nullable String unselectedId,
                                            @Nullable String selectedId) {
            trackSelection.add(Arrays.asList(type, unselectedId, selectedId));
        }

        @Override
        public void onProgramListChanged(int action, int groupId) {
            programList.add(Arrays.asList(action, groupId));
        }

        @Override
        public void onProgramSelectionChanged(int unselectedGroupId, int selectedGroupId) {
            programSelection.add(Arrays.asList(unselectedGroupId, selectedGroupId));
        }

        @Override
        public void onMediaParsed(@NonNull IMedia media) {
            mediaParsed.add(media);
        }

        @Override
        public void onTitlesChanged() {
            titlesChanged.add(0);
        }

        @Override
        public void onTitleSelectionChanged(@NonNull MediaPlayer.Title title, int index) {
            titleSelection.add(Arrays.asList(title, index));
        }

        @Override
        public void onChapterSelectionChanged(@NonNull MediaPlayer.Title title, int titleIndex,
                                              @NonNull MediaPlayer.Chapter chapter,
                                              int chapterIndex) {
            chapterSelection.add(Arrays.asList(title, titleIndex, chapter, chapterIndex));
        }

        @Override
        public void onMediaSubItemsChanged(@NonNull IMedia media) {
            subItemsChanged.add(media);
        }
    }

    private static <T> T take(BlockingQueue<T> queue) throws InterruptedException {
        final T value = queue.poll(TIMEOUT_S, TimeUnit.SECONDS);
        assertNotNull("timeout", value);
        return value;
    }

    private static Media createMock(String params) {
        return new Media(Uri.parse("mock://" + params));
    }

    private static void assertTitleEquals(MediaPlayer.Title expected, MediaPlayer.Title actual) {
        assertEquals(expected.name, actual.name);
        assertEquals(expected.duration, actual.duration);
    }

    @Before
    public void setUp() {
        mContext = new LibVLCTest.Context();
        mListener = new Listener();
        mMediaPlayer = new MediaPlayer(mContext.mLibVLC, mListener);
    }

    @After
    public void tearDown() {
        mMediaPlayer.release();
        mContext.release();
    }

    @Test
    public void runMediaProvider() throws InterruptedException {
        final MediaPlayer mp = mMediaPlayer;
        final ArrayList<Media> medias = new ArrayList<>();
        final int count = 9;
        for (int i = 1; i <= count; ++i)
            medias.add(createMock("length=" + (i * 1000)));

        synchronized (mListener.nextMedias) {
            mListener.nextMedias.addAll(medias.subList(1, count));
        }
        mp.setMedia(medias.get(0));
        mp.play();

        for (int i = 1; i <= count; ++i) {
            final IMedia mediaChanged = take(mListener.mediaChanged);
            final IMedia mediaParsed = take(mListener.mediaParsed);
            assertSame(medias.get(i - 1), mediaChanged);
            assertSame(mediaChanged, mediaParsed);
            assertEquals(i * 1000, mediaParsed.getDuration());
        }

        mp.setMedia(null);
        for (Media media : medias)
            media.release();
    }

    @Test
    public void runPrograms() throws InterruptedException {
        final int PROGRAM_COUNT = 9;
        final MediaPlayer mp = mMediaPlayer;
        final Media media = createMock("audio_track_count=1;program_count=" + PROGRAM_COUNT + ";");
        mp.setMedia(media);
        mp.play();

        int programAddedCount = 0;
        while (true) {
            final List<Integer> argList = take(mListener.programList);
            final int action = argList.get(0);
            if (action == MediaPlayer.ListAction.Added) {
                assertEquals(programAddedCount, (int) argList.get(1));
                if (++programAddedCount == PROGRAM_COUNT)
                    break;
            } else
                assertEquals(MediaPlayer.ListAction.Updated, action);
        }

        final List<Integer> argList = take(mListener.programSelection);
        assertTrue(mListener.programSelection.isEmpty());
        assertEquals(-1, (int) argList.get(0));
        assertEquals(0, (int) argList.get(1));

        mp.setMedia(null);
        media.release();
    }

    @Test
    public void runTracks() throws InterruptedException {
        final int TRACK_COUNT = 9;
        final MediaPlayer mp = mMediaPlayer;
        final Media media = createMock("length=3600000000;audio_track_count=" + TRACK_COUNT + ";");

        mp.setMedia(media);
        IMedia.Track[] tracks = mp.getTracks(IMedia.Track.Type.Audio);
        assertNull(tracks);
        IMedia.Track selectedTrack = mp.getSelectedTrack(IMedia.Track.Type.Audio);
        assertNull(selectedTrack);
        mp.selectTracks(IMedia.Track.Type.Audio, "audio/2");
        mp.play();

        int trackAddedCount = 0;
        while (true) {
            final List<Object> argList = take(mListener.trackList);
            final int action = (Integer) argList.get(0);
            final int type = (Integer) argList.get(1);
            final String id = (String) argList.get(2);
            assertEquals(IMedia.Track.Type.Audio, type);
            assertEquals("audio/" + trackAddedCount, id);

            if (action == MediaPlayer.ListAction.Added) {
                if (++trackAddedCount == TRACK_COUNT)
                    break;
            } else
                assertEquals(MediaPlayer.ListAction.Updated, action);
        }

        final List<Object> argList = take(mListener.trackSelection);
        assertTrue(mListener.trackSelection.isEmpty());
        assertEquals(IMedia.Track.Type.Audio, (int) (Integer) argList.get(0));
        assertNull(argList.get(1));
        assertEquals("audio/2", argList.get(2));

        selectedTrack = mp.getSelectedTrack(IMedia.Track.Type.Audio);
        assertNotNull(selectedTrack);
        tracks = mp.getTracks(IMedia.Track.Type.Audio);
        assertNotNull(tracks);
        assertEquals(TRACK_COUNT, tracks.length);

        assertEquals(tracks[2].id, selectedTrack.id);
        for (int i = 0; i < TRACK_COUNT; i++) {
            final IMedia.Track track = tracks[i];
            assertNotNull(track);
            assertEquals(i == 2, track.selected);
            assertEquals(IMedia.Track.Type.Audio, track.type);
            assertEquals("audio/" + i, track.id);
        }

        final IMedia.Track trackFromId = mp.getTrackFromID("audio/2");
        assertNotNull(trackFromId);
        assertEquals("audio/2", trackFromId.id);
        assertEquals(IMedia.Track.Type.Audio, trackFromId.type);
        assertTrue(trackFromId.selected);
        assertNull(mp.getTrackFromID("audio/" + TRACK_COUNT));

        mp.setMedia(null);
        media.release();
    }

    @Test
    public void runTitlesChapters() throws InterruptedException {
        final int TITLE_COUNT = 9, CHAPTER_COUNT = 5;
        final long LENGTH = 3600000000L;
        final MediaPlayer mp = mMediaPlayer;
        final Media media = createMock("length=" + LENGTH + ";audio_track_count=1;" +
                                       "title_count=" + TITLE_COUNT +
                                       ";chapter_count=" + CHAPTER_COUNT + ";");

        mp.setMedia(media);
        mp.play();

        take(mListener.titlesChanged);
        final MediaPlayer.Title[] titles = mp.getTitles();
        assertNotNull(titles);
        assertEquals(TITLE_COUNT, titles.length);

        for (int i = 0; i < TITLE_COUNT; ++i) {
            assertEquals(LENGTH, titles[i].duration);
            assertEquals("Mock Title " + i + " [1:00:00]", titles[i].name);
        }

        {
            final List<Object> argList = take(mListener.titleSelection);
            assertEquals(0, (int) (Integer) argList.get(1));
            assertTitleEquals(titles[0], (MediaPlayer.Title) argList.get(0));
        }

        mp.setTitle(4);

        {
            final List<Object> argList = take(mListener.titleSelection);
            assertEquals(4, (int) (Integer) argList.get(1));
            assertTitleEquals(titles[4], (MediaPlayer.Title) argList.get(0));
        }

        final MediaPlayer.Chapter[] chapters = mp.getChapters(4);
        assertNotNull(chapters);
        assertEquals(CHAPTER_COUNT, chapters.length);

        for (int chapterIndex = 0; chapterIndex < CHAPTER_COUNT; ++chapterIndex) {
            mp.setChapter(chapterIndex);

            final List<Object> argList = take(mListener.chapterSelection);
            assertEquals(4, (int) (Integer) argList.get(1));
            assertTitleEquals(titles[4], (MediaPlayer.Title) argList.get(0));

            /* Can't compare durations since it's unknown from callbacks */
            final MediaPlayer.Chapter chapter = (MediaPlayer.Chapter) argList.get(2);
            assertEquals(chapterIndex, (int) (Integer) argList.get(3));
            assertEquals(chapters[chapterIndex].name, chapter.name);
        }
        assertTrue(mListener.chapterSelection.isEmpty());

        mp.setMedia(null);
        media.release();
    }

    @Test
    public void runSubItems() throws InterruptedException {
        final MediaPlayer mp = mMediaPlayer;
        final int nodeCount = 99;

        final Media media = createMock("node_count=" + nodeCount);
        mp.setMedia(media);
        IMedia[] lastMediaArray = null;

        for (int nbTest = 0; nbTest < 9; ++nbTest) {
            mp.play();
            assertSame(media, take(mListener.subItemsChanged));
            mp.stopAsync();

            final IMedia[] mediaArray = media.subItems();
            assertEquals(nodeCount, mediaArray.length);

            /* The sub items are new between 2 consecutive playbacks but the
               same within the same playback */
            final IMedia[] sameMediaArray = media.subItems();
            for (int i = 0; i < nodeCount; ++i) {
                final IMedia submedia = mediaArray[i];
                assertNotNull(submedia);
                assertSame(submedia, sameMediaArray[i]);
                if (lastMediaArray != null)
                    assertNotSame(lastMediaArray[i], submedia);
                assertEquals("submock[" + i + "]", submedia.getMeta(IMedia.Meta.Title));
            }

            if (lastMediaArray != null)
                for (IMedia submedia : lastMediaArray)
                    submedia.release();
            for (IMedia submedia : sameMediaArray)
                submedia.release();
            lastMediaArray = mediaArray;
        }

        for (IMedia submedia : lastMediaArray)
            submedia.release();
        mp.setMedia(null);
        media.release();
    }
}
