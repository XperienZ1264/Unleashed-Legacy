# Corre el traductor del port en Android. Aca Python no tiene semaforos entre procesos, que usa multiprocessing.Pool:
# este reparte los grupos entre procesos hijos y junta lo que escribe cada uno.
import multiprocessing, os, pickle, sys, runpy


class Pool:
    def __init__(self, jobs): self.jobs = jobs
    def __enter__(self): return self
    def __exit__(self, *_): return False
    def map(self, work, items, chunksize=1):
        items, children = list(items), []
        for n in range(min(self.jobs, len(items))):
            ends = os.pipe()
            child = os.fork()
            if not child:
                code = 1
                try:
                    os.close(ends[0])
                    with os.fdopen(ends[1], "wb") as out: pickle.dump([work(i) for i in items[n::self.jobs]], out, -1)
                    code = 0
                finally: os._exit(code)
            os.close(ends[1])
            children.append((child, ends[0], n))
        results = [None] * len(items)
        for child, end, n in children:
            with os.fdopen(end, "rb") as made: data = made.read()
            if os.waitpid(child, 0)[1]: raise SystemExit("stop: a translating process failed")
            results[n::self.jobs] = pickle.loads(data)
        return results


class Context: Pool = staticmethod(lambda jobs: Pool(jobs))


multiprocessing.get_all_start_methods = lambda: ["fork"]
multiprocessing.get_context = lambda _: Context
sys.argv = sys.argv[1:]
sys.path.insert(0, os.path.dirname(os.path.abspath(sys.argv[0])))
runpy.run_path(sys.argv[0], run_name="__main__")
