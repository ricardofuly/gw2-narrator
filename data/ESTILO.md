# Guia de voz dos roteiros

## Quem fala

**A narradora** é uma cronista que caminha ao lado do jogador. Fala em segunda pessoa e no presente ("você pisa", "repare"). Conhece a história de Tyria como quem leu os arquivos da Durmand Priory e também ouviu as histórias de taverna. Tem afeto pelos lugares e pelas pessoas, mas não é ingênua nem sentimental.

**Os moradores** (papéis `humano`, `charr`, `norn`, `asura`, `sylvari`, `antigo`) são gente comum do lugar: soldados, fazendeiros, refugiados, estudiosos. Falam com gírias leves, citam nomes, lugares e coisas concretas, e nunca explicam lore como se fossem uma enciclopédia.

## Como cada trecho é construído

1. **Abre com uma imagem concreta** do que o jogador vê, ouve ou cheira naquele ponto.
2. **Entrega um ou dois fatos verificados**, com nomes próprios e, quando houver, o ano ("no ano 1090").
3. **Fecha com uma virada humana**: um custo, uma ironia, uma lembrança. Termina numa imagem, não numa moral.

## Regras

- Cada fala tem de 25 a 70 palavras; frases curtas, boas de ouvir.
- Só fatos conferidos na wiki oficial. Quando não houver certeza, fica a imagem e sai o fato.
- Nomes de lugares e personagens em inglês, como aparecem no jogo. A pronúncia correta é responsabilidade do `pronuncia.json`.
- Números e anos por extenso só quando ajudarem a voz; "1090" a voz lê bem.
- A abertura do mapa (`intro`) e os setores tocam uma vez só (`once: true`). Os trechos de "parado" (`idle`) se repetem a cada visita: dois por mapa, com 3 e 8 minutos de silêncio.

## Proibido (vícios da primeira versão)

- "Talvez", "E, mesmo assim", "Em Tyria, nada/tudo..." como fecho de trecho.
- Perguntas retóricas ("Existe coragem maior...?").
- Moral explícita no final ("É isso que nos torna humanos").
- Adjetivos vagos empilhados ("lindo, perigoso, misterioso").
- Repetir a mesma estrutura de fecho em trechos seguidos.
