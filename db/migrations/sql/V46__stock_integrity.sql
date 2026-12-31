-- V46: запрет скрытия и физического удаления складских позиций с остатком,
-- восстановление распределения старых скрытых позиций и сохранение связей
-- оснастки со скрытыми деталями при редактировании карточки.

CREATE OR REPLACE FUNCTION stock_guard() RETURNS trigger LANGUAGE plpgsql AS $$
DECLARE
 k text;
 allocated bigint;
 diff bigint;
BEGIN
 IF TG_OP='INSERT' THEN
   IF NOT coalesce(NEW.is_deleted,false) AND coalesce(NEW.qty_in_use,0)>0 THEN
     k:=CASE WHEN TG_TABLE_NAME='stock_fixture' THEN 'fixture:'||NEW.id ELSE TG_TABLE_NAME||':'||NEW.id END;
     INSERT INTO stock_holding(key,machine,qty) VALUES(k,'',NEW.qty_in_use)
       ON CONFLICT(key,employee_id,machine) DO UPDATE SET qty=stock_holding.qty+excluded.qty;
   END IF;
 ELSE
   IF NEW.is_deleted AND NOT OLD.is_deleted THEN
     IF coalesce(OLD.qty_in_use,0)>0 THEN
       RAISE EXCEPTION 'Сначала верните или спишите выданное';
     ELSIF coalesce(OLD.qty_on_stock,0)>0 THEN
       RAISE EXCEPTION 'Сначала спишите остаток со склада';
     END IF;
   ELSIF NOT NEW.is_deleted AND OLD.is_deleted THEN
     k:=CASE WHEN TG_TABLE_NAME='stock_fixture' THEN 'fixture:'||NEW.id ELSE TG_TABLE_NAME||':'||NEW.id END;
     SELECT coalesce(sum(qty),0) INTO allocated FROM stock_holding WHERE key=k;
     diff:=coalesce(NEW.qty_in_use,0)::bigint-allocated;
     IF diff<0 THEN
       RAISE EXCEPTION 'Проверьте выдачи перед восстановлением: распределено больше, чем в работе';
     ELSIF diff>0 THEN
       INSERT INTO stock_holding(key,machine,qty) VALUES(k,'',diff)
         ON CONFLICT(key,employee_id,machine) DO UPDATE SET qty=stock_holding.qty+excluded.qty;
     END IF;
   END IF;
   IF (NEW.qty_in_use,NEW.qty_on_stock) IS DISTINCT FROM (OLD.qty_in_use,OLD.qty_on_stock)
      AND current_setting('workshop.stock_op',true) IS DISTINCT FROM 'yes' THEN
     RAISE EXCEPTION 'Измените остаток через Склад';
   END IF;
 END IF;
 RETURN NEW;
END $$;

CREATE OR REPLACE FUNCTION stock_delete_guard() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
 IF coalesce(OLD.qty_on_stock,0)>0 OR coalesce(OLD.qty_in_use,0)>0 THEN
   RAISE EXCEPTION 'Нельзя удалить позицию с остатком';
 END IF;
 RETURN OLD;
END $$;

DO $$
DECLARE t text;
BEGIN
 FOREACH t IN ARRAY ARRAY['milling_tool_catalog','special_milling_tool_catalog','thread_milling_tool_catalog','drilling_tool_catalog','reamer_tool_catalog','countersink_tool_catalog','counterbore_tool_catalog','tap_tool_catalog','turning_holder_catalog','turning_insert_catalog','thread_mill_insert_catalog','milling_insert_catalog','drilling_insert_catalog','spindle_adapter_catalog','spindle_arbor_catalog','spindle_tool_holder_catalog','spindle_collet_catalog','stock_fixture'] LOOP
   EXECUTE format('DROP TRIGGER IF EXISTS stock_balance ON %I',t);
   EXECUTE format('CREATE TRIGGER stock_balance AFTER INSERT OR UPDATE OF qty_in_use,qty_on_stock,is_deleted ON %I FOR EACH ROW EXECUTE FUNCTION stock_guard()',t);
   EXECUTE format('DROP TRIGGER IF EXISTS stock_delete_guard ON %I',t);
   EXECUTE format('CREATE TRIGGER stock_delete_guard BEFORE DELETE ON %I FOR EACH ROW EXECUTE FUNCTION stock_delete_guard()',t);
 END LOOP;
END $$;

CREATE OR REPLACE FUNCTION workshop_stock(p jsonb) RETURNS jsonb LANGUAGE plpgsql AS $$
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
     DELETE FROM stock_fixture_detail l USING details_catalog d
       WHERE l.fixture_id=rid AND l.detail_id=d.id AND NOT d.is_deleted;
   END IF;
   INSERT INTO stock_fixture_detail
     SELECT DISTINCT rid, v.id::bigint FROM jsonb_array_elements_text(p->'details') v(id)
     WHERE NOT EXISTS (SELECT FROM stock_fixture_detail l
                       WHERE l.fixture_id=rid AND l.detail_id=v.id::bigint)
     ON CONFLICT DO NOTHING;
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

-- Существующие связи сохраняются, но устаревший список в клиенте не должен
-- позволять новую привязку к уже скрытой детали.
CREATE FUNCTION check_fixture_detail() RETURNS trigger LANGUAGE plpgsql AS $$
DECLARE hidden boolean;
BEGIN
 SELECT is_deleted INTO hidden FROM details_catalog WHERE id=NEW.detail_id FOR SHARE;
 IF hidden THEN
   RAISE EXCEPTION 'Деталь недоступна. Обновите список деталей';
 END IF;
 RETURN NEW;
END $$;
CREATE TRIGGER active_fixture_detail BEFORE INSERT OR UPDATE OF detail_id
 ON stock_fixture_detail FOR EACH ROW EXECUTE FUNCTION check_fixture_detail();

-- Сервер держит тот же ключ с начала очистки до удаления родительской строки.
CREATE FUNCTION guard_detail_restore() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
 IF NOT pg_try_advisory_xact_lock(47001, hashint8(OLD.id)) THEN
   RAISE EXCEPTION 'Деталь уже удаляется окончательно';
 END IF;
 RETURN NEW;
END $$;
CREATE TRIGGER detail_restore_guard BEFORE UPDATE OF is_deleted ON details_catalog
 FOR EACH ROW WHEN (OLD.is_deleted AND NOT NEW.is_deleted)
 EXECUTE FUNCTION guard_detail_restore();
