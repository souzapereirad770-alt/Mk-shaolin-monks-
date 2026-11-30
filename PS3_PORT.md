# Port PS3: fases 1 a 4

Base: ShaolinMonks-Android 1.1.2 (SDK XboxXBE-Recomp). A memória do jogo continua em ordem x86 (little-endian).
Num host big-endian (PPU do PS3) cada acesso troca os bytes uma vez, e o espaço de endereços é compacto.

Testes no PC: `bash sdk/harness/run_ps3_tests.sh` (9 builds, modos nativo e "como PS3").

## Fase 1: byte-swap (feito)
- `x86_mem.h`: `xbe::ld/st/ldf/stf` e `xbe::Ref`, ativos com host big-endian ou `-DXBE_FORCE_SWAP`.
- `x86_ops.h`: `X86_MEM16/32/64/F32/F64`, x87 80 bits e `rep stos` passam pela camada. `kernel.h`: `R16..W64`.

## Fase 2: endereços compactos e atômicos (feito)
- `-DXBE_COMPACT_MEM`: janelas em vez de 4 GB (física 64 MB vista em 0x80000000 e 0xF0000000, usuário 32 MB, sistema 16 MB,
  pilhas 8 MB; ajustáveis por `XBE_*_WINDOW_MB`). Regiões sem janela são nulas e travam na hora.
- O codegen emite `x86_al/cas/xchg/fadd/for/fand/fxor`; com swap, `xadd` vira laço de CAS.

## Fase 3: SSE/MMX e campos do runtime (feito)
- **SSE/MMX:** lane 0 é sempre a parte baixa, em qualquer host. `movaps/movups` passam por `x86_ld_xmm/x86_st_xmm`,
  as metades de 64 bits por `x86_xq_get/set`, e MMX por `mmx_unpack/mmx_pack` (sem memcpy entre o valor de 64 bits e as lanes).
- **Runtime:** `RF32/WF32/RF64/ReadLE32` em `kernel.h`. Corrigidos: seções críticas e `Interlocked*` (agora atômicos com swap),
  float de `GF`, double do `printf` do kernel, viewport/escala/Z do dispositivo D3D, transformações, material, luzes,
  constantes de vertex e pixel shader, definição do pixel shader.

## Fase 4: código do jogo e verificação no Codespace
- `src/d3d/d3d8.cpp` e `src/game/cheats.cpp` (os do jogo, não os do SDK) com as mesmas correções de float/dword.
- `sdk/harness/build.sh` aceita `XFLAGS`; `sdk/harness/check_generated.sh` confere a sintaxe do código gerado em modo PS3.
- Verificado no Codespace: as ferramentas compilam com o codegen alterado, o `default.xbe` (SHA-1 suportado) recompila
  (27941 funções, 1,27 milhão de instruções) e a primeira partição do código gerado compila em modo PS3.

## Ainda não verificado
- As demais partições do código gerado, `xdk/d3d8.cpp` e os arquivos de `src/` em modo PS3: `bash sdk/harness/check_generated.sh`.
- O jogo rodando em modo PS3 simulado no PC (harness headless com `XFLAGS="-DXBE_COMPACT_MEM -DXBE_FORCE_SWAP"`).
- Nada foi compilado com o toolchain do PS3 (ps3dev) nem rodou num PS3 real.
- No modo compacto não há falha de página: a guarda da pilha e o tratador de SIGSEGV de `app/main.cpp` não funcionam.

## Falta para um executável que rode o jogo
1. **Leituras de dados do jogo pela GPU** (ainda assumem little-endian): índices 16 bits (`d3d8.cpp` ~944), `DrawUp`,
   vértices (`gpu/vertex.cpp`), texturas (`gpu/texture.cpp`, `d3d12.cpp`). Serão reescritas junto com o backend RSX.
2. **Plataforma PS3** (PSL1GHT): `main`, threads do kernel, arquivos, controle, áudio (SPEs depois), backend `gpu::Backend`
   para RSX e shaders do NV2A para RSX. Rede (`xnet.cpp`) pode ficar desligada.
3. **Build**: CMake do PS3 (ps3dev), cortar SDL3/ImGui/toml++ ou trocar por equivalentes, C++20 no GCC do ps3dev.
4. **Pipeline do jogo**: extrair o `default.xbe` do seu ISO, rodar o recompilador no Codespace e compilar o C++ gerado.
5. **Teste intermediário no PC**: harness headless em modo PS3 simulado, antes de tocar no PS3.
6. **Primeiro marco**: executável PS3 que inicia o runtime e roda o jogo sem vídeo, só com log. Valida CPU, memória e threads.
