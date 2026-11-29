# Port PS3: fase 1 (memória com byte-swap)

Base: ShaolinMonks-Android 1.1.2 (SDK XboxXBE-Recomp). A memória do jogo continua em ordem x86 (little-endian);
num host big-endian (PPU do PS3) cada acesso troca os bytes uma vez.

## Feito (testado no PC com `-DXBE_FORCE_SWAP`)
- `sdk/runtime/cpu/x86_mem.h`: `xbe::ld/st` e `xbe::Ref`, ativados quando o host é big-endian ou com `XBE_FORCE_SWAP`.
- `x86_ops.h`: `X86_MEM16/32/64/F32/F64` usam `Ref` no modo swap; x87 80 bits e `rep stos` passam pela mesma camada.
- `kernel.h`: `R16/R32/R64/W16/W32/W64` trocam os bytes.
- `harness/test_mem_swap.cpp`: roda nos dois modos (nativo e swap forçado). Ainda NÃO foi compilado com o código gerado do jogo
  (precisa do `default.xbe`) nem com o toolchain do PS3.

## Falta (achado ao ler o código)
1. **Atômicos** (`lock xadd/cmpxchg/xchg/bts`): `codegen_int.cpp` usa `__atomic_*` direto no ponteiro. No modo swap precisam de um
   laço de CAS com valores trocados (10 pontos no codegen).
2. **SSE**: `movaps/movups` copiam `X86Xmm` inteiro e `movlps` usa `q[0]`. No big-endian `q[]` não coincide com `u[0..1]`;
   precisa trocar por 4 lanes de 32 bits ou acessores.
3. **Structs sobrepostas no runtime**: 51 usos de `G<T>(va)` (kernel, dsound, xnet) e 129 de `HostPtr` leem campos little-endian
   direto; cada campo precisa de swap (ou um tipo `le32` nos structs).
4. **Espaço de endereços**: `memory.cpp` reserva 4 GB com `mmap`. O PS3 não permite. Precisa de tradução compacta
   (tabela de páginas, ou regiões fixas) nas macros `X86_MEM*`.
5. **Plataforma**: backend `gpu::Backend` para RSX, shaders do NV2A para RSX, threads/áudio/arquivos no PSL1GHT, C++20/SDL3/ImGui
   a trocar ou cortar para o GCC do ps3dev.
6. **Desempenho**: tirar áudio, textura e vértice do PPU para os SPEs só depois de rodar.

Ordem sugerida: 4 (endereços) e 1 (atômicos), depois 3 e 2, e só então a plataforma.
