// Teste do processador inteiro (como o REAPER usa): realtime safety, bypass e troca de lookahead.
#include "../Source/PluginProcessor.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <thread>

// ---------- contador de alocacoes ----------
static thread_local bool countAllocs = false;   // so conta na thread que esta processando o audio
static std::atomic<int>  allocCount { 0 };

#if defined (__linux__) && defined (__GLIBC__)
extern "C" void* __libc_malloc (std::size_t);
extern "C" void* __libc_calloc (std::size_t, std::size_t);
extern "C" void* __libc_realloc (void*, std::size_t);
extern "C" void* malloc (std::size_t n)
{
    if (countAllocs) allocCount.fetch_add (1, std::memory_order_relaxed);
    return __libc_malloc (n);
}
extern "C" void* calloc (std::size_t a, std::size_t b)
{
    if (countAllocs) allocCount.fetch_add (1, std::memory_order_relaxed);
    return __libc_calloc (a, b);
}
extern "C" void* realloc (void* p, std::size_t n)
{
    if (countAllocs) allocCount.fetch_add (1, std::memory_order_relaxed);
    return __libc_realloc (p, n);
}
static void* rawAlloc (std::size_t n) { return std::malloc (n); }
#else
static void* rawAlloc (std::size_t n)
{
    if (countAllocs) allocCount.fetch_add (1, std::memory_order_relaxed);
    return std::malloc (n);
}
#endif

void* operator new (std::size_t n)
{
    if (void* p = rawAlloc (n == 0 ? 1 : n)) return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t n) { return operator new (n); }
void  operator delete (void* p) noexcept { std::free (p); }
void  operator delete[] (void* p) noexcept { std::free (p); }
void  operator delete (void* p, std::size_t) noexcept { std::free (p); }
void  operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

static int fails = 0;
static void check (bool ok, const char* what, const juce::String& detail)
{
    std::printf ("%s %s\n        %s\n", ok ? "[OK]   " : "[FALHA]", what, detail.toRawUTF8());
    if (! ok) ++fails;
}

static void setP (AGLProcessor& p, const char* id, float v)
{
    if (auto* prm = p.apvts.getParameter (id))
        prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;   // MessageManager: esta thread e a "thread da interface"
    const double sr = 48000.0;

    // ---------- 1. zero alocacao no processBlock e no bypass ----------
    {
        AGLProcessor p;
        p.setPlayConfigDetails (2, 2, sr, 256);
        p.prepareToPlay (sr, 256);
        p.setCurrentProgram (1);                       // Voz ao vivo (saida travada, Pico suave)
        juce::AudioBuffer<float> buf (2, 1024);
        juce::MidiBuffer midi;
        int allocs = 0;
        for (int k = 0; k < 600; ++k)
        {
            const int bs = (k % 3 == 0) ? 1024 : (k % 3 == 1 ? 256 : 32);
            buf.setSize (2, bs, false, false, true);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < bs; ++i)
                    buf.setSample (c, i, 0.05f * std::sin (0.031f * (float) (k * 1024 + i)) * (k % 50 < 30 ? 1.0f : 0.0f));
            allocCount.store (0);
            countAllocs = true;
            if (k % 7 == 6) p.processBlockBypassed (buf, midi);
            else            p.processBlock (buf, midi);
            countAllocs = false;
            if (allocCount.load() > 0) std::printf ("        bloco %d (%s, %d amostras): %d alocacao(oes)\n", k, k % 7 == 6 ? "bypass" : "normal", bs, allocCount.load());
            allocs += allocCount.load();
        }
        check (allocs == 0, "processBlock e bypass sem alocacao (blocos de 32/256/1024)",
               juce::String (allocs) + " alocacoes em 600 blocos");
    }

    // ---------- 2. bypass com a mesma latencia informada ----------
    for (int la : { 0, 1, 3 })
        for (bool tp : { false, true })
        {
            AGLProcessor p;
            p.setPlayConfigDetails (2, 2, sr, 128);
            setP (p, "outLock", 0.0f);
            setP (p, "lookahead", (float) la);
            setP (p, "truePeak", tp ? 1.0f : 0.0f);
            p.prepareToPlay (sr, 128);
            const int lat = p.getLatencySamples();

            juce::AudioBuffer<float> buf (2, 128);
            juce::MidiBuffer midi;
            int found = -1;
            for (int b = 0; b < 8 && found < 0; ++b)
            {
                buf.clear();
                if (b == 0) { buf.setSample (0, 10, 0.25f); buf.setSample (1, 10, 0.25f); }
                p.processBlockBypassed (buf, midi);
                for (int i = 0; i < 128; ++i)
                    if (std::abs (buf.getSample (0, i)) > 0.2f) { found = b * 128 + i - 10; break; }
            }
            check (found == lat, "bypass atrasa igual a latencia informada",
                   "lookahead " + juce::String (la) + (tp ? " + TP" : "") + ": informada " + juce::String (lat)
                   + " amostras, bypass atrasou " + juce::String (found));
        }

    // ---------- 3. troca de lookahead ao vivo sem estalo e sem passar do teto ----------
    {
        AGLProcessor p;
        p.setPlayConfigDetails (2, 2, sr, 128);
        setP (p, "outLock", 0.0f);
        setP (p, "agOn", 0.0f);                        // so o Limiter, para medir o salto
        setP (p, "threshold", -6.0f);
        setP (p, "ceiling", -6.0f);
        setP (p, "lookahead", 1.0f);
        p.prepareToPlay (sr, 128);
        juce::AudioBuffer<float> buf (2, 128);
        juce::MidiBuffer midi;
        const float ceil = std::pow (10.0f, -6.0f / 20.0f);
        float prev = 0.0f, maxJump = 0.0f, maxOut = 0.0f;
        long long n = 0;
        const int seq[] = { 1, 3, 0, 2, 1, 3 };
        for (int b = 0; b < 6 * 150; ++b)
        {
            if (b % 150 == 0) setP (p, "lookahead", (float) seq[b / 150]);
            for (int i = 0; i < 128; ++i, ++n)
            {
                const float v = 0.3f * std::sin (2.0f * 3.14159265f * 220.0f * (float) n / (float) sr);
                buf.setSample (0, i, v); buf.setSample (1, i, v);
            }
            p.processBlock (buf, midi);
            for (int i = 0; i < 128; ++i)
            {
                const float y = buf.getSample (0, i);
                if (b > 20) maxJump = std::max (maxJump, std::abs (y - prev));
                maxOut = std::max (maxOut, std::abs (y));
                prev = y;
            }
        }
        // seno de 220 Hz, amplitude 0.3: o maior passo normal entre amostras e ~0.0086
        check (maxJump < 0.03f && maxOut <= ceil + 1.0e-6f, "troca de lookahead ao vivo: sem estalo e sem passar do teto",
               "maior salto entre amostras " + juce::String (maxJump, 4) + " (normal ~0.0086), pico "
               + juce::String (20.0f * std::log10 (maxOut), 2) + " dBFS (teto -6)");
    }

    // ---------- 4. preset pedido fora da thread da interface nao mexe nos parametros ali ----------
    {
        AGLProcessor p;
        p.prepareToPlay (sr, 128);
        const float before = p.apvts.getRawParameterValue ("maxBoost")->load();
        std::thread t ([&p] { p.setCurrentProgram (1); });
        t.join();
        const float afterThread = p.apvts.getRawParameterValue ("maxBoost")->load();
        p.setCurrentProgram (1);                       // na thread da interface: aplica na hora
        const float afterUi = p.apvts.getRawParameterValue ("maxBoost")->load();
        check (afterThread == before && afterUi == 18.0f, "preset fora da thread da interface fica pendente",
               "fora: " + juce::String (afterThread, 1) + " (antes " + juce::String (before, 1) + "), na interface: "
               + juce::String (afterUi, 1));
    }

    std::printf ("\nRESULTADO: %s: %d falha(s)\n", fails == 0 ? "TUDO OK" : "FALHOU", fails);
    return fails == 0 ? 0 : 1;
}
