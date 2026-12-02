"""Generate deterministic synthetic commands on stdout."""
import argparse
import random

parser = argparse.ArgumentParser()
parser.add_argument("--count", type=int, default=10000)
parser.add_argument("--seed", type=int, default=20261202)
args = parser.parse_args()
rng = random.Random(args.seed)
print("kind,id,side,price,size")
for sequence in range(1, args.count + 1):
    kind = rng.choices(["gtc", "market", "ioc", "fok", "cancel", "modify"],
                       weights=[50, 5, 5, 5, 25, 10])[0]
    order_id = rng.randint(max(1, sequence-100), sequence) if kind in ("cancel", "modify") else sequence
    print(kind, order_id, rng.choice(["buy", "sell"]), rng.randint(95, 105),
          rng.randint(1, 25), sep=",")
