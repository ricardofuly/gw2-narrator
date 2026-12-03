"""Lista nomes próprios dos roteiros que o dicionário de pronúncia ainda não cobre.

Uso: python -I tools/pronuncia_faltando.py data
"""
import collections
import glob
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tts_engines import Pronunciation  # noqa: E402

data_dir = sys.argv[1]
pron = Pronunciation(os.path.join(data_dir, "pronuncia.json"))
# palavras em português que começam frase ou são nomes já ditos certo em pt
COMUNS = set("""A As O Os E Em De Da Do Das Dos No Na Nos Nas Um Uma Uns Umas Aqui Ali Lá Hoje Ontem Quando Se Ele Ela Eles Elas Eu
Você Nós Para Por Com Sem Mas Que Quem Como Mais Menos Muito Pouco Cada Todo Toda Todos Todas Ninguém Nada Nenhum Isto Isso Este
Esta Estes Estas Esse Essa Aquele Aquela Seu Sua Seus Suas Meu Minha Antes Depois Durante Desde Até Entre Sobre Sob Ao Aos À Às
Olhe Repare Sinta Escute Ouça Feche Pense Ande Toque Encoste Vá Não Sim Já Ainda Também Só Mesmo Assim Agora Nunca Sempre Dizem
Alguns Algumas Alguém Muitos Poucos Outro Outra Outros Diga Tem Há Foi Era É Ser Estar Ficou Cem Mil Três Duas Dois Quatro Seis
Bem-vindo Kryta Primeiro Segundo Na Numa Num Dela Dele Deles Delas Lado Lados Tudo Pode Tecnicamente Instável Claro Ninguém Ouviu
Sylvari Orr Ascalon Tyria Pacto Vigília Sussurros Priorado Ordem Rei Rainha Príncipe Deusa Deus Espíritos Espírito Natureza
Urso Leopardo Neve Lobo Corvo Coruja Sonho Mãe Submundo Behemoth Sombras Cidadela Chama Altas Legiões Garra Jogos Quaggan
Oceano Sem Fim Karka Ancestral Ascensão Cataclismo Cidade Arruinada Templo Prêmio Conselho Arcano Rei Louco Halloween Sem Sol
Erro Guerra Meu Minha Nossa Dormir Fantasmas Eles Elas Ventari Dragonrender Teste Seraph""".split())

counter = collections.Counter()
rx = re.compile(r"\b([A-ZÁÉÍÓÚÂÊÔÃÕÇ][\w'-]*(?:\s+(?:of|the|de)?\s*[A-Z][\w'-]*)*)")
for f in glob.glob(os.path.join(data_dir, "scripts", "pt-BR", "*.json")):
    d = json.load(open(f, encoding="utf-8"))
    for s in d["segments"]:
        for line in s["lines"]:
            text = pron.apply(line["text"], "todos")  # o que sobrar sem troca é candidato
            for m in rx.finditer(text):
                term = m.group(1).strip()
                words = term.split()
                if all(w in COMUNS for w in words):
                    continue
                if not re.search(r"[A-Za-z]", term) or re.search(r"[áéíóúâêôãõç]", term.lower()) and term not in ():
                    # já trocado pelo dicionário (tem acento) ou palavra portuguesa acentuada
                    if all(w in COMUNS or re.search(r"[áéíóúâêôãõç]", w.lower()) for w in words):
                        continue
                counter[term] += 1
for term, n in counter.most_common():
    print(f"{n:3d}  {term}")
