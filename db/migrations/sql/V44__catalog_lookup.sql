CREATE OR REPLACE FUNCTION stock_snapshot() RETURNS jsonb LANGUAGE sql STABLE AS $$
 SELECT jsonb_build_object(
 'items',ARRAY(SELECT to_jsonb(i) || jsonb_build_object('global_id',r.global_id)
               FROM stock_items i LEFT JOIN global_object_registry r
               ON i.key = r.object_type || '_catalog:' || r.object_id
               ORDER BY category,name,key),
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
