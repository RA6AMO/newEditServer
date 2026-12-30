CREATE TABLE stock_employee (
 id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
 name text NOT NULL CHECK(btrim(name)<>''),
 user_id bigint UNIQUE REFERENCES users(id) ON DELETE SET NULL
);
CREATE TABLE stock_machine (
 id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
 name text UNIQUE NOT NULL CHECK(btrim(name)<>'')
);
CREATE TABLE stock_fixture (
 id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
 name text NOT NULL CHECK(btrim(name)<>''),
 section text NOT NULL CHECK(section IN ('Универсальная','Специальная','Комплектующие')),
 kind text NOT NULL CHECK(btrim(kind)<>''),
 unit text NOT NULL CHECK(unit IN ('шт.','компл.')),
 attrs jsonb NOT NULL,
 qty_on_stock integer NOT NULL DEFAULT 0 CHECK(qty_on_stock>=0),
 qty_in_use integer NOT NULL DEFAULT 0 CHECK(qty_in_use>=0),
 is_deleted boolean NOT NULL DEFAULT false
);
CREATE TABLE stock_fixture_detail (
 fixture_id bigint REFERENCES stock_fixture(id),
 detail_id bigint REFERENCES details_catalog(id),
 PRIMARY KEY(fixture_id,detail_id)
);
CREATE INDEX stock_detail_idx ON stock_fixture_detail(detail_id);
CREATE TABLE stock_holding (
 key text NOT NULL, employee_id bigint REFERENCES stock_employee(id),
 machine text NOT NULL, qty integer NOT NULL CHECK(qty>=0),
 UNIQUE NULLS NOT DISTINCT(key,employee_id,machine)
);
CREATE TABLE stock_move (
 id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
 at timestamptz NOT NULL DEFAULT clock_timestamp(), key text NOT NULL,
 action text NOT NULL, qty int NOT NULL CHECK(qty>0),
 from_id bigint REFERENCES stock_employee(id), from_name text, from_machine text,
 to_id bigint REFERENCES stock_employee(id), to_name text, to_machine text, notes text
);
CREATE INDEX stock_move_key_idx ON stock_move(key,id DESC);
CREATE VIEW stock_items AS
SELECT 'milling_tool_catalog:'||id AS key, name, 'Стандартные фрезы' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM milling_tool_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'special_milling_tool_catalog:'||id AS key, name, 'Специальные фрезы' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM special_milling_tool_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'thread_milling_tool_catalog:'||id AS key, name, 'Резьбофрезы' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM thread_milling_tool_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'drilling_tool_catalog:'||id AS key, name, 'Свёрла' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM drilling_tool_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'reamer_tool_catalog:'||id AS key, name, 'Развёртки' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM reamer_tool_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'countersink_tool_catalog:'||id AS key, name, 'Зенковки' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM countersink_tool_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'counterbore_tool_catalog:'||id AS key, name, 'Зенкеры' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM counterbore_tool_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'tap_tool_catalog:'||id AS key, name, 'Метчики' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM tap_tool_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'turning_holder_catalog:'||id AS key, name, 'Токарные державки' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM turning_holder_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'turning_insert_catalog:'||id AS key, name, 'Токарные пластины' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM turning_insert_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'thread_mill_insert_catalog:'||id AS key, name, 'Пластины резьбофрез' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM thread_mill_insert_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'milling_insert_catalog:'||id AS key, name, 'Фрезерные пластины' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM milling_insert_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'drilling_insert_catalog:'||id AS key, name, 'Пластины свёрл' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM drilling_insert_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'spindle_adapter_catalog:'||id AS key, name, 'Адаптеры' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM spindle_adapter_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'spindle_arbor_catalog:'||id AS key, name, 'Оправки' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM spindle_arbor_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'spindle_tool_holder_catalog:'||id AS key, name, 'Инструментальные держатели' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM spindle_tool_holder_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'spindle_collet_catalog:'||id AS key, name, 'Цанги' AS category, 'шт.' AS unit,
       coalesce(qty_on_stock,0) AS stock, coalesce(qty_in_use,0) AS used
FROM spindle_collet_catalog WHERE NOT is_deleted
UNION ALL
SELECT 'fixture:'||id,name,kind,unit,qty_on_stock,qty_in_use FROM stock_fixture WHERE NOT is_deleted;

-- Do not infer the recipients of pre-existing balances.
INSERT INTO stock_holding(key,machine,qty) SELECT key,'',used FROM stock_items WHERE used>0;

CREATE FUNCTION stock_guard() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
 IF TG_OP='INSERT' THEN
   IF coalesce(NEW.qty_in_use,0)>0 THEN
     INSERT INTO stock_holding(key,machine,qty) VALUES (TG_TABLE_NAME||':'||NEW.id,'',NEW.qty_in_use);
   END IF;
 ELSIF NEW.is_deleted AND NOT OLD.is_deleted AND coalesce(OLD.qty_in_use,0)>0 THEN
   RAISE EXCEPTION 'Сначала верните или спишите выданное';
 ELSIF (NEW.qty_in_use,NEW.qty_on_stock) IS DISTINCT FROM (OLD.qty_in_use,OLD.qty_on_stock)
       AND current_setting('workshop.stock_op',true) IS DISTINCT FROM 'yes' THEN
   RAISE EXCEPTION 'Измените остаток через Склад';
 END IF;
 RETURN NEW;
END $$;
DO $$
DECLARE t text;
BEGIN
 FOREACH t IN ARRAY ARRAY['milling_tool_catalog','special_milling_tool_catalog','thread_milling_tool_catalog','drilling_tool_catalog','reamer_tool_catalog','countersink_tool_catalog','counterbore_tool_catalog','tap_tool_catalog','turning_holder_catalog','turning_insert_catalog','thread_mill_insert_catalog','milling_insert_catalog','drilling_insert_catalog','spindle_adapter_catalog','spindle_arbor_catalog','spindle_tool_holder_catalog','spindle_collet_catalog'] LOOP
   EXECUTE format('CREATE TRIGGER stock_balance AFTER INSERT OR UPDATE OF qty_in_use,qty_on_stock,is_deleted ON %I FOR EACH ROW EXECUTE FUNCTION stock_guard()',t);
 END LOOP;
END $$;

CREATE FUNCTION stock_snapshot() RETURNS jsonb LANGUAGE sql STABLE AS $$
 SELECT jsonb_build_object(
 'items',ARRAY(SELECT to_jsonb(i) FROM stock_items i ORDER BY category,name,key),
 'machines',ARRAY(SELECT to_jsonb(m) FROM stock_machine m ORDER BY name),
 'employees',ARRAY(SELECT to_jsonb(e) FROM stock_employee e ORDER BY name,id),
 'users',ARRAY(SELECT jsonb_build_object('id',id,'username',username) FROM users ORDER BY username),
 'details',ARRAY(SELECT jsonb_build_object('id',id,'name',name,'part_number',part_number) FROM details_catalog WHERE NOT is_deleted ORDER BY part_number),
 'fixtures',ARRAY(SELECT attrs || jsonb_build_object('name',name,'id',id,'section',section,'kind',kind,'unit',unit,
   'details',ARRAY(SELECT detail_id FROM stock_fixture_detail WHERE fixture_id=f.id ORDER BY detail_id))
   FROM stock_fixture f WHERE NOT is_deleted ORDER BY name,id),
 'holdings',ARRAY(SELECT to_jsonb(h) FROM stock_holding h WHERE qty>0 ORDER BY key,machine),
 'history',ARRAY(SELECT to_jsonb(m) FROM stock_move m ORDER BY id DESC)
 )
$$;

CREATE FUNCTION workshop_stock(p jsonb) RETURNS jsonb LANGUAGE plpgsql AS $$
DECLARE
 op text:=p->>'action'; k text:=p->>'key'; rid bigint:=coalesce((p->>'id')::bigint,0);
 nm text:=btrim(p->>'name'); u bigint:=nullif((p->>'user_id')::bigint,0);
 a jsonb; tbl text; obj bigint; s int; w int; n int;
 src bigint:=nullif((p->>'from_id')::bigint,0); dest bigint:=nullif((p->>'to_id')::bigint,0);
 sm text:=btrim(coalesce(p->>'from_machine','')); dm text:=btrim(coalesce(p->>'to_machine',''));
 held boolean; prior_unit text;
BEGIN
 IF op='list' THEN RETURN stock_snapshot(); END IF;
 IF op='machine' THEN
   IF rid=0 THEN
     INSERT INTO stock_machine(name) VALUES(nm);
   ELSE
     SELECT name INTO STRICT sm FROM stock_machine WHERE id=rid FOR UPDATE;
     UPDATE stock_machine SET name=nm WHERE id=rid;
     UPDATE stock_holding SET machine=nm WHERE machine=sm;
   END IF;
 ELSIF op='employee' THEN
   IF rid=0 THEN INSERT INTO stock_employee(name,user_id) VALUES(nm,u);
   ELSE UPDATE stock_employee SET name=nm,user_id=u WHERE id=rid;
     IF NOT FOUND THEN RAISE EXCEPTION 'Сотрудник не найден'; END IF;
   END IF;
 ELSIF op='fixture' THEN
   SELECT coalesce(jsonb_object_agg(key,value),'{}') INTO a FROM jsonb_each(p)
     WHERE key IN ('code','inventory','location','notes','manufacturer','dimensions','weight','condition','material','photo','drawing','model');
   IF rid=0 THEN
     INSERT INTO stock_fixture(name,section,kind,unit,attrs) VALUES(nm,p->>'section',p->>'kind',p->>'unit',a) RETURNING id INTO rid;
   ELSE
     SELECT unit INTO prior_unit FROM stock_fixture WHERE id=rid FOR UPDATE;
     IF NOT FOUND THEN RAISE EXCEPTION 'Оснастка не найдена'; END IF;
     IF prior_unit<>p->>'unit' AND EXISTS(SELECT FROM stock_move WHERE key='fixture:'||rid) THEN
       RAISE EXCEPTION 'После первой операции менять единицу учёта нельзя';
     END IF;
     UPDATE stock_fixture SET name=nm,section=p->>'section',kind=p->>'kind',unit=p->>'unit',attrs=a WHERE id=rid;
     DELETE FROM stock_fixture_detail WHERE fixture_id=rid;
   END IF;
   INSERT INTO stock_fixture_detail SELECT DISTINCT rid,value::bigint FROM jsonb_array_elements_text(p->'details');
 ELSIF op IN ('issue','return','receive','transfer','writeoff') THEN
   n:=(p->>'qty')::int;
   IF n IS NULL OR n<=0 THEN RAISE EXCEPTION 'Укажите положительное количество'; END IF;
   IF NOT EXISTS(SELECT FROM stock_items WHERE key=k) THEN RAISE EXCEPTION 'Позиция не найдена'; END IF;
   tbl:=CASE WHEN split_part(k,':',1)='fixture' THEN 'stock_fixture' ELSE split_part(k,':',1) END;
   obj:=split_part(k,':',2)::bigint;
   EXECUTE format('SELECT coalesce(qty_on_stock,0),coalesce(qty_in_use,0) FROM %I WHERE id=$1 AND NOT is_deleted FOR UPDATE',tbl)
     INTO STRICT s,w USING obj;
   held:=op IN ('return','transfer') OR (op='writeoff' AND coalesce((p->>'from_holding')::boolean,false));
   IF NOT held THEN src:=NULL; sm:=''; END IF;
   IF op NOT IN ('issue','transfer') THEN dest:=NULL; dm:='';
   ELSIF dest IS NULL AND dm='' THEN RAISE EXCEPTION 'Выберите сотрудника или укажите станок';
   END IF;
   -- Lock names in stable order while a transfer is in progress.
   PERFORM id FROM stock_machine WHERE name IN (sm,dm) ORDER BY id FOR SHARE;
   IF dm<>'' AND NOT EXISTS(SELECT FROM stock_machine WHERE name=dm) THEN
     RAISE EXCEPTION 'Станок не найден. Обновите справочник';
   END IF;
   IF op='transfer' AND src IS NOT DISTINCT FROM dest AND sm=dm THEN RAISE EXCEPTION 'Выберите другого получателя'; END IF;
   IF held THEN
     UPDATE stock_holding SET qty=qty-n WHERE key=k AND employee_id IS NOT DISTINCT FROM src AND machine=sm AND qty>=n;
     IF NOT FOUND OR w<n THEN RAISE EXCEPTION 'У получателя недостаточно единиц'; END IF;
     w:=w-n;
   ELSIF op IN ('issue','writeoff') THEN
     IF s<n THEN RAISE EXCEPTION 'Недостаточно на складе'; END IF;
     s:=s-n;
   END IF;
   IF op IN ('issue','transfer') THEN
     INSERT INTO stock_holding VALUES(k,dest,dm,n) ON CONFLICT(key,employee_id,machine)
       DO UPDATE SET qty=stock_holding.qty+excluded.qty;
     w:=w+n;
   ELSIF op IN ('receive','return') THEN s:=s+n;
   END IF;
   PERFORM set_config('workshop.stock_op','yes',true);
   EXECUTE format('UPDATE %I SET qty_on_stock=$1, qty_in_use=$2 WHERE id=$3',tbl) USING s,w,obj;
   PERFORM set_config('workshop.stock_op','no',true);
   INSERT INTO stock_move(key,action,qty,from_id,from_name,from_machine,to_id,to_name,to_machine,notes)
     VALUES(k,op,n,src,coalesce((SELECT name FROM stock_employee WHERE id=src),
       CASE WHEN held AND sm='' THEN 'Не распределено' WHEN NOT held AND op<>'receive' THEN 'Склад' ELSE '' END),sm,
       dest,coalesce((SELECT name FROM stock_employee WHERE id=dest),CASE WHEN op IN ('receive','return') THEN 'Склад' ELSE '' END),dm,p->>'notes');
 ELSE RAISE EXCEPTION 'Неизвестная операция';
 END IF;
 RETURN stock_snapshot();
EXCEPTION
 WHEN raise_exception THEN RETURN jsonb_build_object('error',SQLERRM);
 WHEN unique_violation THEN RETURN jsonb_build_object('error',CASE WHEN op='machine' THEN 'Такой станок уже есть' ELSE 'Учётная запись уже привязана' END);
 WHEN integrity_constraint_violation OR data_exception OR no_data_found THEN RETURN jsonb_build_object('error','Проверьте поля и обновите данные');
END $$;
