"""One-way copy from the local legacy schema. Never re-import over a running town."""
import argparse
from pathlib import Path

FIELDS = 'profession,strength,skill,hearts,stamina,coins,inventory,meals,arrested,crimes,revision'


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def migrate(db, source='aitown', target='aitown_s1'):
    require((source,target) in [('aitown','aitown_s1'), ('aitown_market_qa','aitown_s1_qa'),
                               ('aitown','aitown_s1_rehearsal')], 'Unexpected town database')
    with db.cursor() as q:
        def run(sql, args=None):
            q.execute(sql, args)
            return q.fetchall()

        run(f"CREATE DATABASE IF NOT EXISTS {target} CHARACTER SET utf8mb4")
        run(f"USE {target}")
        for sql in Path(__file__).with_name('residents.sql').read_text(encoding='utf8').split(';'):
            if sql.strip():
                run(sql)
        if target != 'aitown_s1_rehearsal':
            for table in ('accounts','characters','npc_spawns','town_market','merchant_orders','robberies'):
                rights = 'SELECT,INSERT' if table in ('accounts','npc_spawns','robberies') else 'SELECT,INSERT,UPDATE'
                run(f"GRANT {rights} ON {target}.{table} TO 'town_game'@'127.0.0.1'")
        if run("SELECT source_name FROM migration_state"):
            return
        run('START TRANSACTION WITH CONSISTENT SNAPSHOT')
        try:
            require(not run('SELECT 1 FROM characters LIMIT 1'), 'Refusing to overwrite existing residents')
            old = run(f"SELECT login_key,nickname,pin_salt,pin_verifier,{FIELDS} FROM {source}.players ORDER BY login_key")
            for key,name,salt,verifier,*data in old:
                run(f"INSERT INTO characters(name,control_type,{FIELDS}) VALUES(%s,0," +
                    ','.join(['%s']*len(data))+')', (name,*data))
                run('INSERT INTO accounts(login_key,pin_salt,pin_verifier,character_id) VALUES(%s,%s,%s,%s)',
                    (key,salt,verifier,q.lastrowid))
            merchant = run(f"SELECT strength,coins,inventory,safe_until,market,revision FROM {source}.merchants WHERE id=1")
            power,coins,bag,safe,market,rev = merchant[0]
            require(not market or len(market.split(','))==8, 'Invalid market')
            run("INSERT INTO characters(name,control_type,profession,strength,skill,hearts,stamina,coins,inventory,safe_until,revision) "
                "VALUES('阿福',1,2,%s,%s,3,5,%s,%s,%s,%s)",(power,20-power,coins,bag,safe,rev))
            afu=q.lastrowid
            run("INSERT INTO npc_spawns VALUES('resident_001',%s)",(afu,))
            run('INSERT INTO town_market VALUES(1,%s)',(','.join(market.split(',')[:5]),))
            run('INSERT INTO merchant_orders VALUES(%s,%s)',(afu,','.join(market.split(',')[5:])))
            run(f"INSERT INTO robberies SELECT battle_id,character_id,%s,won,coins,wheat,fish,created_at FROM {source}.robberies r "
                "JOIN accounts a ON r.login_key=a.login_key WHERE npc_id=1",(afu,))
            require(old == run(f'SELECT login_key,name,pin_salt,pin_verifier,{FIELDS} FROM accounts JOIN characters USING(character_id) WHERE control_type=0 ORDER BY login_key'),'Player mismatch')
            require(merchant == run("SELECT strength,coins,inventory,safe_until,IF(board='','',CONCAT(board,',',delivery)),revision "
                "FROM characters JOIN merchant_orders USING(character_id) CROSS JOIN town_market WHERE character_id=%s",(afu,)), 'Merchant mismatch')
            raids=run(f'SELECT battle_id,login_key,npc_id,won,coins,wheat,fish,created_at FROM {source}.robberies ORDER BY battle_id')
            require(raids==run('SELECT battle_id,login_key,1,won,coins,wheat,fish,created_at FROM robberies JOIN accounts ON attacker_id=character_id WHERE target_id=%s ORDER BY battle_id',(afu,)), 'Raid mismatch')
            run('INSERT INTO migration_state(source_name) VALUES(%s)', (source,))
            db.commit()
            print(f'{target} verified players={len(old)} raids={len(raids)} merchant={afu} coins={coins} revision={rev}')
        except Exception:
            db.rollback()
            raise


if __name__ == '__main__':
    from start_mysql import ROOT, DATA, pymysql, HOST, PORT
    parser=argparse.ArgumentParser()
    parser.add_argument('mode',choices=['qa','rehearsal','live'])
    mode=parser.parse_args().mode
    with pymysql.connect(host=HOST,port=PORT,user='root',password=(ROOT/'admin.key').read_text().strip(),
                         autocommit=True,charset='utf8mb4') as db:
        with db.cursor() as q:
            q.execute("SELECT @@datadir")
            require(Path(q.fetchone()[0]).resolve()==DATA.resolve(), "Unexpected MySQL instance")
        migrate(db,'aitown_market_qa' if mode=='qa' else 'aitown','aitown_s1'+dict(qa='_qa',rehearsal='_rehearsal',live='')[mode])
