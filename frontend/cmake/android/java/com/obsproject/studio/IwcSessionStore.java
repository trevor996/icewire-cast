package com.obsproject.studio;

import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;

import java.nio.ByteBuffer;
import java.security.GeneralSecurityException;
import java.security.KeyStore;
import java.io.IOException;

import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;

/** Keeps the remembered ICEWIRE session encrypted using an Android Keystore key. */
public final class IwcSessionStore {
    private static final String PROVIDER = "AndroidKeyStore";
    private static final String ALIAS = "ICEWIRE Cast cloud session v1";
    private static final String CIPHER = "AES/GCM/NoPadding";
    private static final int IV_BYTES = 12;
    private static final int TAG_BITS = 128;
    private static final byte FILE_VERSION = 1;

    private IwcSessionStore() {}

    private static synchronized SecretKey key(boolean create)
            throws GeneralSecurityException, IOException {
        KeyStore store = KeyStore.getInstance(PROVIDER);
        store.load(null);
        if (store.getKey(ALIAS, null) instanceof SecretKey) {
            return (SecretKey) store.getKey(ALIAS, null);
        }
        if (!create) {
            return null;
        }
        KeyGenerator generator = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, PROVIDER);
        generator.init(new KeyGenParameterSpec.Builder(ALIAS,
                KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
                .setKeySize(256)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                .build());
        return generator.generateKey();
    }

    public static byte[] protect(byte[] session) {
        try {
            Cipher cipher = Cipher.getInstance(CIPHER);
            cipher.init(Cipher.ENCRYPT_MODE, key(true));
            byte[] iv = cipher.getIV();
            if (iv.length != IV_BYTES) {
                return null;
            }
            byte[] encrypted = cipher.doFinal(session);
            return ByteBuffer.allocate(1 + iv.length + encrypted.length)
                    .put(FILE_VERSION).put(iv).put(encrypted).array();
        } catch (GeneralSecurityException | IOException | RuntimeException unavailable) {
            return null;
        }
    }

    public static byte[] unprotect(byte[] stored) {
        if (stored.length <= 1 + IV_BYTES + TAG_BITS / 8 || stored[0] != FILE_VERSION) {
            return null;
        }
        try {
            SecretKey secret = key(false);
            if (secret == null) {
                return null;
            }
            Cipher cipher = Cipher.getInstance(CIPHER);
            cipher.init(Cipher.DECRYPT_MODE, secret, new GCMParameterSpec(TAG_BITS, stored, 1, IV_BYTES));
            return cipher.doFinal(stored, 1 + IV_BYTES, stored.length - 1 - IV_BYTES);
        } catch (GeneralSecurityException | IOException | RuntimeException unavailable) {
            return null;
        }
    }
}
