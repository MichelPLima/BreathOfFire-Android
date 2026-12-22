package io.github.michelplima.breathoffire

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class AtualizacaoTest {
    @Test fun comparaVersoes() {
        assertTrue(Atualizacao.maisNova("0.3.13-android.2", "0.3.13-android.1"))
        assertTrue(Atualizacao.maisNova("0.3.14-android.1", "0.3.13-android.2"))
        assertTrue(Atualizacao.maisNova("0.10.0", "0.9.9"))
        assertTrue(Atualizacao.maisNova("0.1.1", "0.1"))
        assertFalse(Atualizacao.maisNova("0.1.0", "0.1"))
        assertFalse(Atualizacao.maisNova("0.3.13-android.2", "0.3.13-android.2"))
        assertFalse(Atualizacao.maisNova("0.3.13-android.9", "0.3.14-android.1"))
    }
}
