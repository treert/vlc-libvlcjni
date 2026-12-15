package org.videolan.libvlc;

import static org.junit.Assert.*;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.Test;
import org.junit.runner.RunWith;

import java.util.Arrays;

@RunWith(AndroidJUnit4.class)
public class LibVLCTest {

    protected static class Context {
        LibVLC mLibVLC;

        Context() {
            mLibVLC = new LibVLC(InstrumentationRegistry.getInstrumentation().getTargetContext(),
                    Arrays.asList("-vv"));
            assertNotNull(mLibVLC);
        }

        void release() {
            mLibVLC.release();
        }
    }

    @Test
    public void run() {
        Context ctx = new Context();
        ctx.release();
    }
}
