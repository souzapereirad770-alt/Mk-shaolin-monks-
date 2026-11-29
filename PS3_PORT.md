# Port PS3: fases 1 e 2

Base: ShaolinMonks-Android 1.1.2 (SDK XboxXBE-Recomp). A memória do jogo continua em ordem x86 (little-endian).
Num host big-endian (PPU do PS3) cada acesso troca os bytes uma vez, e o espaço de endereços é compacto.

Testes: `bash sdk/harness/run_ps3_tests.sh` (6 builds no PC, modos nativo e "como PS3").

## Fase 1: byte-swap (feito)
- `x86_mem.h`: `xbe::ld/st` e `xbe::Ref`, ativos com host big-endian ou `-DXBE_FORCE_SWAP`.
- `x86_ops.h`: `X86_MEM16/32/64/F32/F64`, x87 80 bits e `rep stos` passam pela camada. `kernel.h`: `R16..W64`.

## Fase 2: endereços compactos e atômicos (feito)
- **Endereços:** `-DXBE_COMPACT_MEM` troca o `base + endereço` (4 GB reservados) por janelas: os 4 bits de cima do endereço
  guest escolhem a janela (`xbe::g_region[16]`), o resto é o deslocamento. Janelas: RAM física 64 MB (vista em 0x80000000 e
  0xF0000000, mesmos bytes), usuário 32 MB, sistema 16 MB, pilhas 8 MB (ajustáveis: `XBE_USER_WINDOW_MB`,
  `XBE_SYSTEM_WINDOW_MB`, `XBE_STACK_WINDOW_MB`). Total 120 MB. Regiões sem janela são nulas e travam na hora.
  Todos os acessos do código gerado (`X86_MEM*`, `X86_PTR`, `rep movs/stos`), `kernel.h`, `boot.cpp` e `memory.cpp` usam isso.
- **Atômicos:** o codegen (`codegen_int.cpp`) agora emite `x86_al/cas/xchg/fadd/for/fand/fxor` em vez de `__atomic_*`.
  Com swap, `xadd` vira laço de CAS e or/and/xor passam direto. Mesmo comportamento no PC.

## Ainda não verificado
- O codegen alterado não foi compilado (precisa do Zydis) nem o código gerado do jogo (precisa do `default.xbe`).
  Regenerar e compilar o jogo com `XBE_COMPACT_MEM` é o próximo teste real.
- Nada foi compilado com o toolchain do PS3 (ps3dev).
- No modo compacto não há falha de página: a guarda da pilha e o tratador de SIGSEGV de `app/main.cpp` não funcionam.
  Endereço nulo ou fora das janelas trava por ponteiro nulo; acesso dentro de uma janela mas fora do alocado não avisa.

## Falta
1. **SSE**: `movaps/movups` copiam `X86Xmm` inteiro e `movlps` usa `q[0]`; no big-endian `q[]` não coincide com `u[0..1]`.
2. **Structs sobrepostas no runtime**: 51 usos de `G<T>(va)` (kernel, dsound, xnet) e 129 de `HostPtr` leem campos
   little-endian direto; cada campo precisa de swap (ou tipo `le32`).
3. **Plataforma**: backend `gpu::Backend` para RSX, shaders do NV2A, threads/áudio/arquivos no PSL1GHT, C++20/SDL3/ImGui
   a trocar ou cortar para o GCC do ps3dev.
4. **Desempenho**: SPEs para áudio, textura e vértice só depois de rodar no PPU.
